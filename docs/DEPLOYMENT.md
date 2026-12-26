# DREAM deployment guide

DREAM is a local, one-shot command-line planning application. This guide covers repeatable builds, installable archives, and container execution. It does not define a hosted HTTP service or certify plans for emergency response.

## Requirements

- CMake 3.20 or newer and a C++17 compiler for native builds.
- Python 3.9+ for the CLI integration tests.
- Docker Engine for container builds and runs.

The C++ application has no third-party runtime libraries or environment variables.

## Reproducible native build

Configure, build, and test:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Build the optional benchmark target:

```bash
cmake --preset benchmarks
cmake --build --preset benchmarks
ctest --preset benchmarks
```

Run a scenario preflight before planning:

```bash
./build/release/dream --scenario examples/demo.dream --validate
```

## Native Windows build

From PowerShell with CMake and Visual Studio Build Tools installed:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\dream.exe --scenario examples/demo.dream --validate
.\build\Release\dream.exe --scenario examples/demo.dream --json
```

Install and create a Windows ZIP package:

```powershell
cmake --install build --config Release --prefix .\stage
cpack --config build\CPackConfig.cmake -C Release -G ZIP
```

CI exercises the MSVC build, CTest integration suite, CLI commands, install step, and ZIP archive generation on a Windows runner.

## Install and package

Install into a staging prefix:

```bash
cmake --install build/release --prefix ./stage
```

Generate ZIP and TGZ packages:

```bash
cpack --config build/release/CPackConfig.cmake
```

The package contains the CLI, sample scenario, README, changelog, scenario-format guide, JSON output contract, JSON Schema, and deployment guide. On a tagged release commit to main, CI publishes Linux TGZ/ZIP and Windows ZIP archives as GitHub Release assets after both platform jobs pass.

## Container build and run

Build the local image:

```bash
docker build --tag dream:1.3.0 .
```

Confirm the executable and non-root runtime identity:

```bash
docker run --rm --read-only --network none --cap-drop=ALL --security-opt=no-new-privileges:true dream:1.3.0 --version
docker image inspect dream:1.3.0 --format '{{.Config.User}}'
```

Run the bundled example:

```bash
docker run --rm --read-only --network none --cap-drop=ALL --security-opt=no-new-privileges:true dream:1.3.0 --scenario examples/demo.dream --json
```

Mount external scenario data read-only:

```bash
docker run --rm \
  --read-only --network none --cap-drop=ALL --security-opt=no-new-privileges:true \
  --mount type=bind,src="$PWD/scenarios",dst=/scenarios,readonly \
  dream:1.3.0 --scenario /scenarios/incident.dream --json
```

For PowerShell, use an absolute path in the mount source:

```powershell
docker run --rm --mount "type=bind,src=$((Resolve-Path .\scenarios).Path),dst=/scenarios,readonly" dream:1.3.0 --scenario /scenarios/incident.dream --json
```

The container does not need network access to plan. It runs as UID/GID 10001. The recommended invocation uses a read-only root filesystem, no network, no Linux capabilities, and no-new-privileges. Prefer stdout output for JSON pipelines; for --output, mount an explicitly writable report directory and ensure the container UID can write to it.

## Operational deployment checklist

1. Build from a reviewed commit and retain its commit ID with the release artifact.
2. Validate scenario syntax and all dynamic road updates before planning.
3. Independently verify road status, travel-time inputs, demand, and shelter capacities with responsible data owners.
4. Store source scenarios separately from generated reports and keep dated backups.
5. Review unserved demand and capacity bottlenecks instead of treating an incomplete plan as complete.
6. Have an authorized human validate every plan against current local conditions and organizational procedures.
7. Run exercises and document failure handling before any operational use.

DREAM is not a certified emergency-management system. Its current optimizer is a static network model. It does not model hazard propagation, time-dependent traffic, vehicle dispatch, turn restrictions, population vulnerability, or live feeds. Do not use its output as the sole basis for a real evacuation or any life-safety decision.
