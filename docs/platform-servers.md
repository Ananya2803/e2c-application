# Platform servers

The **Add Asset** dialog can build and start the pinned ArduPilot or PX4 UAV SDK from the
`orchestrator/` submodule, so you don't have to run a vehicle server yourself.

This needs Docker Desktop, OrbStack or Docker Engine, running and usable by your user without
`sudo`. **Connect to existing server** works without Docker, for every asset type, including
USV and UUV.

## Connections

- **UDP:** E2C exposes the MAVLink port you choose and picks a free local gRPC port.
- **Serial on Linux:** the chosen device is mapped into the SDK container.
- **Serial on macOS:** the first serial asset installs MAVProxy 1.8.74 into a private Python
  environment in the app's data folder. This needs Python 3 and network access once.
- **Serial on Windows:** not supported yet, because Docker Desktop can't pass serial ports into
  containers.

## Configuration

Set `E2C_ORCHESTRATOR_DIR` to use a different orchestrator checkout. Otherwise E2C uses a saved
path or the pinned submodule.

Containers started by E2C are labelled and managed separately from the orchestrator's own
`docker compose up` stack.
