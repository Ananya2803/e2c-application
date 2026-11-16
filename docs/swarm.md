# Swarm implementation

Last reviewed against commit `9266c3c` on 2026-08-10.

## Summary

E2C currently implements swarm control inside the Ground Control Station. It is a centralized,
operator-supervised Boids controller for homogeneous groups of UAVs or USVs. The GCS reads each
member's telemetry, calculates a short look-ahead target for every member, and sends the existing
per-vehicle `gotoLocationAsync` command through `VehicleCommandApi` every 500 ms.

There is no separate swarm RPC, vehicle-side swarm process, leader vehicle, or peer-to-peer vehicle
coordination. A swarm therefore depends on the GCS, every member's command link, and sufficiently
fresh telemetry for the whole run.

## What is implemented

- Create and delete named groups containing at least three connected assets.
- UAV and USV groups, with all members required to have the same asset type.
- Exclusive membership: an asset can belong to only one group at a time.
- A map-selected destination representing the desired swarm centroid.
- Configurable separation and maximum speed.
- A common UAV altitude expressed relative to each UAV's own home position.
- Automatic arm and UAV takeoff/altitude preparation when starting guidance.
- Standalone group commands for Arm, Take Off, Land, Disarm, RTL/Return to Base, Hold, and retrying
  a failed Hold.
- Rolling Boids guidance using separation, alignment, cohesion, destination translation, and outlier
  recovery.
- Arrival confirmation, no-progress detection, command timeouts, Hold-on-fault behavior, and
  best-effort preparation rollback.
- A Swarms tab showing members, connectivity, state, status, destination, and errors.
- A map destination marker whose tooltip shows distance from the live swarm centroid.
- Confirmation dialogs for group actions and locking of conflicting individual commands and mission
  uploads while an asset is assigned to a group.

## Architecture

The implementation follows the repository's existing layers:

| Layer | Main code | Responsibility |
| --- | --- | --- |
| Domain | `src/domain/swarm/Boids.h`, `Boids.cpp` | Swarm types, defaults, geographic projection, centroid/radius calculations, and the pure Boids solver. |
| Application | `src/application/swarm/SwarmController.h`, `SwarmController.cpp` | Group lifecycle, telemetry validation, state machine, command fan-out, guidance ticks, rollback, and fault handling. |
| UI | `CreateSwarmDialog`, `SwarmPanel`, `MainWindow` | Group creation, operator controls and confirmations, map selection, status presentation, and command interlocks. |
| Map | `MapWorkspacePanel`, `MapWidget` | Swarm destination marker and live centroid-to-destination distance. |
| Vehicle boundary | `application/vehicle/VehicleCommandApi.h` | Existing asynchronous arm, takeoff, mode, and goto commands plus the latest telemetry snapshot. |

The controller is backend-agnostic because it only uses `VehicleCommandApi`. It does not add or
change protobuf messages. Commands reach each asset through the command backend already selected
for that connection.

```mermaid
flowchart LR
  Operator["Operator / Swarms tab"] --> MainWindow["MainWindow integration"]
  MainWindow --> Controller["SwarmController (500 ms tick)"]
  Controller --> Solver["Domain Boids solver"]
  Controller --> API["VehicleCommandApi per member"]
  API --> Vehicles["UAV or USV command servers"]
  Vehicles -->|telemetry snapshots| API
  MainWindow --> Map["Map destination and centroid distance"]
```

## Group model and defaults

`SwarmDefinition` holds the runtime group data:

- generated UUID, name, and asset type (`uav` or `usv`);
- member asset IDs;
- `BoidsConfig`;
- optional centroid destination; and
- optional common UAV relative altitude.

The controller keeps definitions and runtime state in memory. They are not persisted to settings or
disk, so groups, destinations, and run state are lost when the app exits.

| Setting | UAV default | USV default | Operator-editable |
| --- | ---: | ---: | --- |
| Separation distance | 15 m | 8 m | Yes, 3–100 m |
| Maximum speed | 8 m/s | 3 m/s | Yes, 0.5–20 m/s |
| Maximum acceleration | 3 m/s² | 1 m/s² | No |
| Arrival radius | 10 m | 5 m | No |
| Destination centroid tolerance | 2 m | 1 m | No |
| No-progress timeout | 30 s | 30 s | No |
| Target look-ahead | 2 s | 2 s | No |
| Separation weight | 1.8 | 1.8 | No |
| Alignment weight | 1.0 | 1.0 | No |
| Cohesion weight | 0.8 | 0.8 | No |
| Destination weight | 1.2 | 1.2 | No |
| Outlier recovery weight | 0.6 | 0.6 | No |

The neighbor radius is derived as four times the configured separation. UAV altitude is editable
from 10 m through 1,000 m above each member's home; the controller does not require a common mean
sea-level home altitude.

## Boids guidance

The domain solver projects latitude/longitude into a local east/north plane centered on the group's
geographic centroid. Longitude averaging and deltas are wrapped, including across the date line.
For each member it calculates:

1. **Separation** from neighbors closer than the configured separation. Coincident members get a
   deterministic opposing direction so they can separate.
2. **Alignment** toward the average velocity of neighbors within the neighbor radius.
3. **Cohesion** toward the average position of those neighbors.
4. **Outlier recovery** toward the group centroid when the member itself is beyond the neighbor
   radius.
5. **Destination translation** using the same centroid-to-destination direction for every member.
   This moves the formation around the destination instead of pulling all vehicles onto one point.

The combined acceleration and desired velocity are clamped to the configured limits. Guidance
slows as the centroid approaches the destination and returns a target two seconds ahead of each
member's current position. For UAVs, every rolling target carries the configured common relative
altitude; USV targets use altitude zero.

The application controller checks the group at 500 ms intervals, but issues a target batch only
after every member has contributed a newer position sample. It waits for every target command in
the current batch to be accepted before issuing the next batch. A rejected rolling target is
retried twice at 250 ms intervals so a temporary busy/mode-transition response from one member does
not fault the whole group. An unavailable member, a rejection after all three attempts, or a batch
taking longer than three seconds faults the group and starts Hold handling.

Velocity comes directly from north/east telemetry when available. Otherwise, the controller
estimates velocity from successive positions and their GCS receipt timestamps.

## Lifecycle and states

```mermaid
stateDiagram-v2
  [*] --> Ready: create group
  Ready --> Preparing: Start or UAV Take Off
  Completed --> Preparing: Start or UAV Take Off
  Faulted --> Preparing: Start or UAV Take Off
  Preparing --> Running: preparation complete and Start requested
  Preparing --> Holding: Take Off reaches altitude, stop, timeout, or failure
  Running --> Holding: destination reached, stop, Land, or fault
  Ready --> Returning: RTL / Return to Base
  Running --> Returning: RTL / Return to Base
  Completed --> Returning: RTL / Return to Base
  Returning --> Completed: every member reaches home
  Returning --> Holding: stop, Land, or fault
  Holding --> Ready: clean Hold or completed standalone command
  Holding --> Completed: arrival Hold acknowledged
  Holding --> Faulted: fault Hold or Hold rejection
```

`Holding` is an active transitional state while the controller waits for Hold, direct group-command,
or rollback work. `Ready`, `Completed`, and `Faulted` are inactive states.

### Starting a USV group

1. Validate the destination, group size, member connections, telemetry freshness/position, GPS fix
   when reported, and known armed state.
2. Arm only members that report disarmed.
3. Enter `Running` immediately after arm commands are accepted.

### Starting a UAV group

1. Perform the same validation and also require valid relative altitude for every member and a
   configured common altitude of at least 10 m.
2. Arm only members that report disarmed.
3. For a member already at least 1 m airborne, send a goto at its current latitude/longitude and
   the common relative altitude. For a landed member, send Take Off to that altitude.
4. Require three new telemetry samples per member within ±2 m of the common altitude.
5. Enter `Running` for Start, or Hold and return to `Ready` for the standalone Take Off action.

Preparation has a 60-second deadline. If it fails, the controller commands Hold to all available
members, lands members it took off, and disarms members it armed once they are below 1 m. It does
not roll back vehicles that were already armed or airborne before preparation. Rollback is
best-effort and faults after 60 seconds if safe state cannot be confirmed.

### Destination completion

The group completes only after three new, complete telemetry samples where both conditions hold:

- the swarm centroid is inside the type-specific destination tolerance; and
- the maximum member distance from the centroid is no larger than the neighbor radius.

The controller then commands Hold. For UAVs it prefers a goto at each current horizontal position
and the configured common altitude; if that target cannot be calculated, it falls back to autopilot
Hold. USVs use autopilot Hold. The state becomes `Completed` after Hold acknowledgements. A Hold
rejection changes the state to `Faulted`.

### No-progress handling

Running progress is measured as centroid distance plus any formation radius beyond the neighbor
radius. An improvement must exceed 0.5 m. If the metric does not improve within the configured
30-second timeout, the group faults and Hold is attempted.

### RTL / Return to Base

RTL stops Boids target generation and sends return mode to every member. The controller then
monitors each vehicle's own telemetry home position:

- a member is horizontally home inside the configured arrival radius;
- a UAV must also be below 1 m relative altitude;
- after a five-second grace period, an unfinished member must report an RTL, Return, or Land-like
  flight mode; and
- aggregate distance plus UAV altitude must improve by more than 0.5 m within 30 seconds.

The group becomes `Completed` when every member is home. Missing/stale telemetry, command rejection,
leaving return/landing mode, or no progress faults the group and attempts Hold.

## Validation and safety behavior

- Telemetry must have been received by the GCS within the previous two seconds.
- Latitude and longitude must be finite and in range.
- If GPS fix type is present, it must be at least 3 (3D fix).
- Start requires a known armed state for every member.
- UAV Start/Take Off requires a usable relative altitude for every member.
- UAV Disarm is rejected until every member is below 1 m relative altitude.
- Group actions are dispatched asynchronously and generally require acceptance from every targeted
  member.
- Faults switch from navigation to Hold instead of continuing partial guidance.
- Operator confirmation is required in the UI before Start, Arm, Take Off, Land, Disarm, and RTL.
- Assigning an asset to any swarm group locks its individual controls and blocks mission upload,
  even when the group is currently stopped.
- Removing an active member first attempts to stop the group. A group is automatically deleted if
  fewer than three members remain.
- App shutdown offers to Hold all active groups, waits up to three seconds, and asks for an explicit
  override if Hold remains unresolved.

## UI workflow

1. Connect at least three UAVs or at least three USVs.
2. Open the **Swarms** tab and choose **Create**.
3. Name the group and select at least three same-type, unassigned members.
4. Adjust separation, maximum speed, and—on UAV groups—altitude above home.
5. Choose **Set Destination on Map**, then click the desired centroid location.
6. Use **Start** to prepare members and begin guidance.
7. Use **Hold Swarm**, **RTL to Set Homes**, or **Land** as appropriate.

The panel exposes standalone Arm, Take Off, Land, and Disarm actions for group flight lifecycle
control without starting Boids navigation. The destination marker remains visible while the group
exists and reports its live distance from the swarm center.

## Current limitations and non-features

- Swarm state is not persisted and cannot be recovered after a GCS restart.
- The GCS is a single point of coordination; guidance does not continue if it or the links fail.
- There is no dedicated swarm protocol, synchronized command execution time, or atomic multi-asset
  transaction. Acceptance callbacks can arrive at different times.
- There is no explicit leader/follower mode, fixed formation geometry, formation rotation, or slot
  assignment.
- Separation is a steering heuristic, not guaranteed collision avoidance. There is no obstacle,
  terrain, geofence, regulatory, or path-planning integration.
- Guidance supports one centroid destination, not routes, waypoint missions, coverage patterns, or
  dynamic retasking while active.
- Groups cannot mix asset types, and the minimum size is fixed at three.
- Only separation, maximum speed, and UAV relative altitude are editable in the UI. Other solver
  weights, tolerances, acceleration, and timeouts are compile-time defaults.
- Preflight checks do not currently gate on battery level, link quality, satellite count, HDOP/VDOP,
  health flags, or mode capability.
- Group membership is tied to live asset objects. There is no automatic group restoration when an
  asset reconnects.
- Hold and preparation rollback are best-effort. Disconnected members cannot be commanded, and
  rollback sends Land/Disarm without waiting for those command callbacks before continuing its
  telemetry-based checks.

This feature should therefore be treated as an experimental, supervised GCS coordination layer,
not as a certified collision-avoidance or autonomous multi-vehicle safety system.

## Tests

The current automated coverage is split across:

- `tests/unit/BoidsTests.cpp`: 10 tests for projection/date-line behavior, separation, destination
  translation, outlier recovery, approach speed, speed limits, and centroid calculation.
- `tests/unit/SwarmControllerTests.cpp`: 21 tests for group validation, start/preparation, altitude
  handling, lifecycle commands, arrival/no-progress behavior, RTL, faults, Hold retry, and rollback.
- `tests/ui/ShellWidgetTests.cpp`: swarm dialog homogeneity, individual-command locking, panel state
  and control visibility, and preservation of in-progress configuration edits.

Run the focused suites with:

```bash
ctest --test-dir build/debug -R 'BoidsTests|SwarmControllerTests|ShellWidgetTests' --output-on-failure
```

## Code map

| File | Why it matters |
| --- | --- |
| `src/domain/swarm/Boids.h` | Public swarm data model, state enum, defaults, and solver API. |
| `src/domain/swarm/Boids.cpp` | Boids steering and geographic math. |
| `src/application/swarm/SwarmController.h` | Application-facing swarm operations and signals. |
| `src/application/swarm/SwarmController.cpp` | Runtime state machine, validation, telemetry loop, commands, Hold, RTL, and rollback. |
| `src/ui/dialogs/CreateSwarmDialog.cpp` | Same-type, minimum-size group creation UI. |
| `src/ui/panels/SwarmPanel.cpp` | Swarm status, settings, and group command controls. |
| `src/ui/main_window/MainWindow.cpp` | Composition, confirmations, map workflow, interlocks, asset removal, and shutdown behavior. |
| `src/ui/widgets/MapWidget.cpp` | Swarm destination marker and centroid-distance tooltip. |
| `tests/unit/BoidsTests.cpp` | Pure solver tests. |
| `tests/unit/SwarmControllerTests.cpp` | Controller and failure-path tests. |
