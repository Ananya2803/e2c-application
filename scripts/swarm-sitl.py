#!/usr/bin/env python3
"""Launch N ArduPilot SITL copters arranged in a ring for swarm testing.

Each instance pushes MAVLink over UDP to 127.0.0.1:<base-port + i>
(14550, 14551, ...) and gets SYSID <i + 1>. Drones are placed on a circle
so that adjacent drones are --spacing meters apart.

Requires a built SITL binary (./waf configure --board sitl && ./waf copter)
in the ArduPilot tree. Uses only the Python standard library.

Examples:
  ./scripts/swarm-sitl.py 4
  ./scripts/swarm-sitl.py 6 --spacing 25 --speedup 2
  ./scripts/swarm-sitl.py 3 --location -35.363262,149.165237,584,353 --wipe
"""

import argparse
import math
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_ARDUPILOT = Path(os.environ.get("ARDUPILOT_HOME", Path.home() / "Programming/ardupilot"))
DEFAULT_LOCATION = "-35.363262,149.165237,584,353"  # CMAC
METERS_PER_DEG_LAT = 111319.5


def parse_location(text):
    parts = text.split(",")
    if len(parts) != 4:
        raise argparse.ArgumentTypeError("location must be lat,lon,alt,heading")
    try:
        lat, lon, alt, heading = (float(part) for part in parts)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(f"invalid location number: {exc}")
    if not -90.0 <= lat <= 90.0 or not -180.0 <= lon <= 180.0:
        raise argparse.ArgumentTypeError("latitude/longitude out of range")
    return lat, lon, alt, heading


def ring_homes(count, base, spacing):
    """Place drones on a circle so adjacent drones are `spacing` meters apart."""
    lat, lon, alt, heading = base
    if count == 1:
        return [(lat, lon, alt, heading)]
    radius = spacing / (2.0 * math.sin(math.pi / count))
    meters_per_deg_lon = METERS_PER_DEG_LAT * math.cos(math.radians(lat))
    homes = []
    for index in range(count):
        angle = 2.0 * math.pi * index / count
        north = radius * math.cos(angle)
        east = radius * math.sin(angle)
        homes.append((lat + north / METERS_PER_DEG_LAT,
                      lon + east / meters_per_deg_lon, alt, heading))
    return homes


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("count", type=int, help="number of SITL instances to launch")
    parser.add_argument("--spacing", type=float, default=20.0,
                        help="distance in meters between adjacent drones (default: 20)")
    parser.add_argument("--location", type=parse_location, default=parse_location(DEFAULT_LOCATION),
                        metavar="LAT,LON,ALT,HEADING",
                        help=f"swarm center home (default: {DEFAULT_LOCATION})")
    parser.add_argument("--base-port", type=int, default=14550,
                        help="first UDP output port; instance i uses base-port + i (default: 14550)")
    parser.add_argument("--ardupilot", type=Path, default=DEFAULT_ARDUPILOT,
                        help=f"ArduPilot source tree (default: $ARDUPILOT_HOME or {DEFAULT_ARDUPILOT})")
    parser.add_argument("--model", default="quad", help="SITL frame model (default: quad)")
    parser.add_argument("--speedup", type=float, default=1.0, help="simulation speedup (default: 1)")
    parser.add_argument("--stream-rate", type=int, default=4,
                        help="telemetry stream rate in Hz for position/attitude/status (default: 4)")
    parser.add_argument("--wipe", action="store_true", help="wipe each instance's EEPROM on start")
    args = parser.parse_args()

    if args.count < 1:
        parser.error("count must be at least 1")

    binary = args.ardupilot / "build/sitl/bin/arducopter"
    defaults = args.ardupilot / "Tools/autotest/default_params/copter.parm"
    if not binary.is_file():
        sys.exit(f"error: SITL binary not found at {binary} — build with "
                 "'./waf configure --board sitl && ./waf copter'")
    if not defaults.is_file():
        sys.exit(f"error: default parameter file not found at {defaults}")

    homes = ring_homes(args.count, args.location, args.spacing)
    instances_root = args.ardupilot / "swarm_sitl"
    instances_root.mkdir(parents=True, exist_ok=True)

    # Copter builds default all SERIAL0 stream rates to 0, so a bare SITL sends only
    # heartbeats unless the GCS requests streams (MAVProxy normally does this).
    # Bake the rates in so telemetry and GPS flow to any listener unprompted.
    # ArduPilot master names these MAV1_*; stable releases use SR0_*. Unknown
    # parameter names in a defaults file are ignored, so write both.
    rate = args.stream_rate
    streams = [
        ("EXT_STAT", rate),   # SYS_STATUS, GPS_RAW_INT
        ("POSITION", rate),   # GLOBAL_POSITION_INT
        ("EXTRA1", rate),     # ATTITUDE
        ("EXTRA2", rate),     # VFR_HUD
        ("EXTRA3", 2),        # AHRS, battery, system time
        ("RAW_SENS", 2),
        ("RC_CHAN", 2),
        ("PARAMS", 10),
    ]
    stream_defaults = instances_root / "stream_rates.parm"
    stream_defaults.write_text(
        "".join(f"{prefix}{name} {value}\n"
                for prefix in ("MAV1_", "SR0_") for name, value in streams))

    processes = []
    log_files = []

    print(f"Launching {args.count} SITL instance(s), spacing {args.spacing:g} m")
    print(f"{'#':>2}  {'sysid':>5}  {'udp out':>16}  {'home':<24}  workdir")
    for index, (lat, lon, alt, heading) in enumerate(homes):
        workdir = instances_root / f"instance_{index}"
        workdir.mkdir(parents=True, exist_ok=True)
        port = args.base_port + index
        command = [
            str(binary),
            "--model", args.model,
            "--instance", str(index),
            "--sysid", str(index + 1),
            "--speedup", str(args.speedup),
            "--defaults", f"{defaults},{stream_defaults}",
            "--serial0", f"udpclient:127.0.0.1:{port}",
            "--home", f"{lat:.7f},{lon:.7f},{alt:g},{heading:g}",
        ]
        if args.wipe:
            command.append("--wipe")
        log_file = open(workdir / "sitl.log", "w")
        process = subprocess.Popen(command, cwd=workdir, stdout=log_file,
                                   stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        processes.append(process)
        log_files.append(log_file)
        print(f"{index:>2}  {index + 1:>5}  udp:127.0.0.1:{port}  "
              f"{lat:.6f},{lon:.6f}  {workdir}")

    print("\nAll instances launched. Logs: <workdir>/sitl.log. Ctrl-C to stop.", flush=True)

    def shutdown(*_):
        print("\nStopping SITL instances...")
        for process in processes:
            if process.poll() is None:
                process.terminate()
        deadline = time.monotonic() + 5.0
        for process in processes:
            remaining = max(0.0, deadline - time.monotonic())
            try:
                process.wait(timeout=remaining)
            except subprocess.TimeoutExpired:
                process.kill()
        for log_file in log_files:
            log_file.close()
        sys.exit(0)

    signal.signal(signal.SIGINT, shutdown)
    signal.signal(signal.SIGTERM, shutdown)

    while True:
        for index, process in enumerate(processes):
            code = process.poll()
            if code is not None:
                print(f"error: instance {index} exited with code {code} "
                      f"(see {instances_root / f'instance_{index}' / 'sitl.log'})")
                shutdown()
        time.sleep(1.0)


if __name__ == "__main__":
    main()
