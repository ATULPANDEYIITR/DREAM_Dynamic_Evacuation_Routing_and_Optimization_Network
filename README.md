# DREAM: Dynamic Evacuation Routing and Optimization Network

DREAM 1.2.0 (unreleased) is a C++17 command-line planning tool for capacity-aware evacuation routing. It models origins, road intersections, shelters, road travel times, road throughput limits, closures, and congestion. Its min-cost maximum-flow solver first maximizes the number of people evacuated, then minimizes total person-minutes, and reports demand that cannot be assigned with the available network capacity.

> **Operational safety:** DREAM is a planning and demonstration tool, not a certified emergency-management system. Its flow solution is globally optimal only for the static mathematical model described below. It does not model time windows, live traffic updates during a run, hazard spread, vehicle fleets, turn restrictions, or population-specific needs. Do not use its output as the sole basis for a real evacuation, dispatch, road closure, or life-safety decision. Real deployments require validated local data, independent verification, specialist review, fail-safe procedures, and exercises with the responsible authorities.

## Features

- Min-cost maximum-flow optimization: maximize evacuated people, then minimize total person-minutes.
- Capacity-aware routing over an undirected road network with one shared throughput constraint across both directions.
- Congestion-adjusted travel-time costs included in the global flow objective.
- Runtime road closures and reopenings without editing the scenario file.
- Origin demand, shelter capacity, and shared road throughput constraints.
- Deterministic allocation order and explicit reporting of unserved demand.
- Strict scenario validation with source file and line-number error messages.
- Human-readable terminal reports and versioned machine-readable JSON output.
- Published JSON Schema for validating and integrating plan reports.
- Standard-library-only C++17 implementation, CMake build, and CTest tests.
- Optional Python launcher that configures/builds with CMake and starts the C++ executable.

## Requirements

- CMake 3.20 or newer.
- A C++17-capable compiler (GCC 9+, Clang 10+, or a current MSVC toolchain).
- Python 3.9+ only when using the optional main.py launcher or CLI integration test.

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

The C++ suite covers global throughput optimization, minimum total travel cost, shared bidirectional road capacity, road closure rerouting, congestion effects, shelter capacity, unreachable demand, scenario parsing, and invalid input rejection. When Python 3.9+ is available, CTest also runs the CLI JSON integration test.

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

The last command above reopens O1-J1, because updates are applied from left to right. A congestion multiplier of 1.0 means no extra delay; larger values increase the route's travel-time cost. Roads are undirected.

## Machine-readable JSON output

Add --json to write one JSON report to standard output:

```bash
./build/dream --scenario examples/demo.dream --json
```

The JSON report contains a schema version, application and executable versions, the scenario path, the optimization objective and capacity unit, summary totals, route allocations, per-origin unserved demand, and a safety notice. It is suitable for piping into another local tool:

```bash
./build/dream --scenario examples/demo.dream --json | python -m json.tool
```

Errors continue to go to standard error and use a non-zero exit code. The output contract is documented in [docs/JSON_OUTPUT.md](docs/JSON_OUTPUT.md), and the schema is [docs/dream-output.schema.json](docs/dream-output.schema.json). The schema version changes only when the JSON contract requires a breaking change; the executable version is reported separately.

## Scenario configuration

Scenarios are UTF-8 text files. Each non-comment line is one NODE or EDGE record. Lines beginning with # are ignored. See [docs/SCENARIO_FORMAT.md](docs/SCENARIO_FORMAT.md) for the complete grammar and validation rules.

Example:

```text
NODE O1 "North Ward" ORIGIN 120 0
NODE J1 "Central Junction" INTERSECTION 0 0
NODE S1 "Civic Shelter" SHELTER 0 120
EDGE O1 J1 8.0 100 OPEN 1.0
EDGE J1 S1 7.0 100 OPEN 1.0
```

NODE fields are id, quoted display name, type, origin demand, and shelter capacity. EDGE fields are endpoint IDs, base travel time in minutes, throughput capacity in people per planning run, status (OPEN or CLOSED), and congestion multiplier. Origin demand and shelter capacity must be positive for their respective node types; unused fields must be zero. Node display names must be enclosed in double quotes, and effective road travel times must remain finite.

## Configuration and environment

DREAM has no environment-based configuration. The network is supplied through the scenario file and optional command-line road updates. The .env.example file documents that no environment variables are needed. Do not put credentials or private operational data in a committed scenario file.

## Architecture

- src/evacuation.hpp: network model and public planning data structures.
- src/evacuation.cpp: input validation, scenario parsing, shared-capacity road modelling, min-cost maximum-flow construction, and flow decomposition into route allocations.
- src/min_cost_flow.hpp: successive shortest augmenting path solver with Johnson potentials and integral residual capacities.
- main.cpp: command-line parsing, dynamic network updates, human-readable reports, and JSON serialization.
- tests/test_evacuation.cpp: dependency-free C++ unit test executable registered with CTest.
- tests/cli_json_smoke.py: end-to-end CLI test for JSON output and runtime updates.
- docs/dream-output.schema.json: JSON Schema for the machine-readable report.
- examples/demo.dream: sample two-origin, two-shelter network.
- main.py: optional build-and-run convenience launcher; the routing engine remains implemented in C++.
- benchmarks/benchmark_planner.cpp: optional synthetic-grid benchmark, enabled with DREAM_BUILD_BENCHMARKS=ON.

### Planning method and assumptions

For each planning run, DREAM builds a min-cost maximum-flow network. A super-source connects to origins with their demand capacities, shelters connect to a super-sink with their shelter capacities, and each undirected road is represented by an entry node, an exit node, and one central capacity arc. The central arc ensures traffic in both directions shares the same road capacity. Its cost is the road's congestion-adjusted travel time. The solver uses successive shortest augmenting paths with Johnson potentials and residual reverse arcs, so later augmentations can revise earlier assignments. It stops when no additional evacuation flow is feasible or all origin demand is served. The final integral flow is decomposed into origin-to-shelter route allocations.

For the static model supplied in a scenario, the solver first finds a maximum feasible evacuation flow and then a minimum-cost solution among flows of that maximum size. The cost is total person-minutes (people multiplied by their route travel minutes), and each road's capacity is shared across both directions. This optimality claim applies only to that model and its input data. The application does not model time-expanded traffic, turn restrictions, vehicle fleets, population vulnerability, hazard spread, uncertainty, or live sensor feeds. Road and shelter capacities are totals for one planning run, not rates per hour. Refresh the scenario and updates before each new run.

## Benchmark

The optional synthetic-grid benchmark measures network construction and min-cost maximum-flow optimization separately. It uses four origins, four shelters, and an open rectangular road grid. It requires no external packages or live data.

Build the optional benchmark target:

```bash
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DDREAM_BUILD_BENCHMARKS=ON
cmake --build build-bench --target dream_benchmark --parallel
```

Run a 20-by-20 grid:

```bash
./build-bench/dream_benchmark 20 20
```

On Windows with Visual Studio:

```powershell
cmake -S . -B build-bench -DDREAM_BUILD_BENCHMARKS=ON
cmake --build build-bench --config Release --target dream_benchmark
.\build-bench\Release\dream_benchmark.exe 20 20
```

Dimensions must be between 5 and 80. CI runs both 12-by-12 and 40-by-40 grids as smoke/scaling checks. The output reports node and road counts, requested and evacuated people, route allocations, network build time, optimization time, and total person-minutes. Use identical hardware, compiler, build type, and dimensions when comparing changes. This benchmark is a reproducibility aid, not a service-level target or a substitute for testing representative local networks.

## Deployment

DREAM is a local command-line application. No hosted service or deployment target is configured or required by this repository. For controlled operational use, package a reviewed build with a validated scenario and the responsible organization's procedures; do not expose it as a public service without a separate security, reliability, and operational design.

## Troubleshooting

- CMake is too old: install CMake 3.20 or newer, then rerun the configure command.
- No C++ compiler is found: install a C++17 toolchain and ensure CMake can locate it.
- Scenario cannot be opened: run the program from the repository root or pass an explicit path with --scenario.
- Unknown road / node: check that IDs are exact and each EDGE references two declared nodes.
- No feasible route: check road closures, disconnected graph components, positive capacities, and the availability of a shelter reachable from each origin.
- Unserved demand: inspect the reported origin totals and compare road and shelter capacities with total demand. The planner does not silently discard unserved people.
- JSON consumer rejects output: check the schema_version, validate against the checked-in JSON Schema, and keep standard error separate from standard output.
- Python launcher fails: build directly with the CMake commands above; Python is only a convenience wrapper.

## License

No license has been added or changed. The repository's existing licensing status remains unchanged.
