# DREAM: Dynamic Evacuation Routing and Optimization Network

DREAM is a C++17 command-line planning tool for capacity-aware evacuation routing. It models origins, road intersections, shelters, road travel times, road throughput limits, closures, and congestion. It produces a proposed allocation of evacuees to shelters and reports any demand that cannot be assigned with the available network capacity.

> **Operational safety:** DREAM is a planning and demonstration tool, not a certified emergency-management system. Its greedy assignment heuristic is not guaranteed to find a globally optimal multi-route plan. Do not use its output as the sole basis for a real evacuation, dispatch, road closure, or life-safety decision. Real deployments require validated local data, independent verification, specialist review, fail-safe procedures, and exercises with the responsible authorities.

## Features

- Capacity-aware routing over an undirected road network.
- Shortest-path travel costs adjusted by per-road congestion multipliers.
- Runtime road closures and reopenings without editing the scenario file.
- Origin demand, shelter capacity, and shared road throughput constraints.
- Deterministic allocation order and explicit reporting of unserved demand.
- Strict scenario validation with source file and line-number error messages.
- Standard-library-only C++17 implementation, CMake build, and CTest unit tests.
- Optional Python launcher that configures/builds with CMake and starts the C++ executable.

## Requirements

- CMake 3.20 or newer.
- A C++17-capable compiler (GCC 9+, Clang 10+, or a current MSVC toolchain).
- Python 3.9+ only when using the optional `main.py` launcher.

No database, API key, network connection, third-party C++ package, or environment variable is required.

## Build

From the repository root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

On a multi-configuration generator such as Visual Studio, build the Release configuration:

```powershell
cmake -S . -B build
cmake --build build --config Release
```

## Test

Single-configuration generator:

```bash
ctest --test-dir build --output-on-failure
```

Visual Studio / multi-configuration generator:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

The test suite covers shortest-path selection, road closure rerouting, congestion effects, shared road capacity, shelter capacity, unreachable demand, scenario parsing, and invalid input rejection.

## Run

Run the sample network from the repository root:

```bash
./build/dream
```

On Windows with Visual Studio:

```powershell
.\build\Release\dream.exe
```

The optional Python launcher automatically configures and builds the C++ executable when it is missing:

```bash
python main.py
```

Show command options or the version:

```bash
./build/dream --help
./build/dream --version
```

Use a different scenario:

```bash
./build/dream --scenario examples/demo.dream
```

Apply dynamic road updates for one planning run. Updates are applied in command-line order:

```bash
./build/dream --scenario examples/demo.dream \
  --close-edge O1 J1 \
  --congestion J2 S1 1.8 \
  --open-edge O1 J1
```

The last command above reopens `O1`–`J1`, because updates are applied from left to right. A congestion multiplier of `1.0` means no extra delay; larger values increase the route's travel-time cost. Roads are undirected.

## Scenario configuration

Scenarios are UTF-8 text files. Each non-comment line is one `NODE` or `EDGE` record. Lines beginning with `#` are ignored. See [`docs/SCENARIO_FORMAT.md`](docs/SCENARIO_FORMAT.md) for the complete grammar and validation rules.

Example:

```text
NODE O1 "North Ward" ORIGIN 120 0
NODE J1 "Central Junction" INTERSECTION 0 0
NODE S1 "Civic Shelter" SHELTER 0 120
EDGE O1 J1 8.0 100 OPEN 1.0
EDGE J1 S1 7.0 100 OPEN 1.0
```

`NODE` fields are `id`, quoted display name, type, origin demand, and shelter capacity. `EDGE` fields are endpoint IDs, base travel time in minutes, throughput capacity in people per planning run, status (`OPEN` or `CLOSED`), and congestion multiplier. Origin demand and shelter capacity must be positive for their respective node types; unused fields must be zero. Node display names must be enclosed in double quotes, and effective road travel times must remain finite.

## Configuration and environment

DREAM has no environment-based configuration. The network is supplied through the scenario file and optional command-line road updates. [`.env.example`](.env.example) documents that no environment variables are needed. Do not put credentials or private operational data in a committed scenario file.

## Architecture

- `src/evacuation.hpp`: network model and public planning data structures.
- `src/evacuation.cpp`: input validation, scenario parsing, shortest-path search, residual-capacity accounting, and allocation planning.
- `main.cpp`: command-line parsing, dynamic network updates, and human-readable report output.
- `tests/test_evacuation.cpp`: dependency-free unit test executable registered with CTest.
- `examples/demo.dream`: sample two-origin, two-shelter network.
- `main.py`: optional build-and-run convenience launcher; the routing engine remains implemented in C++.

### Planning method and assumptions

For each planning run, the engine initializes remaining road and shelter capacities. It repeatedly finds feasible origin-to-shelter shortest paths using Dijkstra's algorithm, where each road cost is `travel_minutes × congestion_factor`. It selects the currently lowest-cost origin/shelter pair, assigns the maximum number of people permitted by the origin's remaining demand, shelter's remaining capacity, and every road's remaining capacity on that path, then deducts those capacities before the next iteration. IDs provide deterministic tie-breaking for origin/shelter selection.

This is a deterministic greedy heuristic for a capacitated multi-origin, multi-shelter problem. It is not a global optimizer, does not model time-expanded traffic, turn restrictions, vehicle fleets, population vulnerability, hazard spread, road directionality, or uncertainty, and does not ingest live sensor feeds. Road and shelter capacities are totals for one planning run, not rates per hour. The scenario and all updates must be refreshed before a new planning run to represent changing conditions.

## Deployment

DREAM is a local command-line application. No hosted service or deployment target is configured or required by this repository. For controlled operational use, package a reviewed build with a validated scenario and the responsible organization's procedures; do not expose it as a public service without a separate security, reliability, and operational design.

## Troubleshooting

- **CMake is too old:** install CMake 3.20 or newer, then rerun the configure command.
- **No C++ compiler is found:** install a C++17 toolchain and ensure CMake can locate it.
- **Scenario cannot be opened:** run the program from the repository root or pass an explicit path with `--scenario`.
- **Unknown road / node:** check that IDs are exact and each `EDGE` references two declared nodes.
- **No feasible route:** check road closures, disconnected graph components, positive capacities, and the availability of a shelter reachable from each origin.
- **Unserved demand:** inspect the reported origin totals and compare road and shelter capacities with total demand. The planner does not silently discard unserved people.
- **Python launcher fails:** build directly with the CMake commands above; Python is only a convenience wrapper.

## License

No license has been added or changed. The repository's existing licensing status remains unchanged.
