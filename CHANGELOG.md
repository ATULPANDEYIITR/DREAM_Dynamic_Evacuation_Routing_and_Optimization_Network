# Changelog

All notable project changes are recorded here.

## [1.3.0] - 2026-12-26

### Added
- GeoJSON FeatureCollection input for geographic node and road networks, preserving the existing optimization engine.
- WGS84 longitude/latitude validation, geodesic road-length calculation, endpoint alignment checks, and constant-speed travel-time derivation.
- GeoJSON plan export containing source nodes, road geometries, and optimized evacuation-route LineStrings.
- GeoJSON unit tests, CLI integration tests, a synthetic sample network, and a format guide.

### Deployment and quality
- Versioned the deployable CLI to 1.3.0 and extended Linux/GCC and Windows/MSVC CI to build and exercise the geographic workflow.
- Added GeoJSON input and route-export checks to install and restricted-container smoke tests.

## [Unreleased]

### Added

- Machine-readable CLI output through `--json`, with a versioned report contract and JSON Schema.
- CTest-driven end-to-end CLI checks for JSON serialization, escaped identifiers, scenario paths with spaces, and runtime road closures.
- A documented output model so plans can be consumed by external tools without changing the dependency-free C++ planning core.
- Scenario preflight validation with node, road, origin, shelter, and demand summaries.
- JSON report file export with a guard against overwriting the input scenario.
- CMake install rules, Release/benchmark presets, CPack ZIP/TGZ packaging, and a non-root container image.
- CI checks for validation, staged installation, Linux TGZ/ZIP and Windows ZIP packages, restricted container execution, and cross-platform smoke tests.

## [1.1.0] - 2026-12-22

Released as [DREAM v1.1.0](https://github.com/ATULPANDEYIITR/DREAM_Dynamic_Evacuation_Routing_and_Optimization_Network/releases/tag/v1.1.0) after the main-branch build, tests, version check, and CI-gated tag/release workflow passed.

### Added

- Global min-cost maximum-flow evacuation optimization. The engine maximizes the number of people evacuated, then minimizes total person-minutes.
- Shared-capacity road gadgets so traffic in opposite directions consumes the same road capacity.
- Flow decomposition into deterministic origin-to-shelter route allocations and unserved-demand reporting.
- Regression coverage for reassignment, global throughput, bidirectional road capacity, and minimum total travel cost.
- Synchronized CMake and executable version reporting to `1.1.0`, with a CI version assertion.

## [1.0.0] - 2026-12-22

Initial functional release. The main-branch release workflow publishes the backup-before-agent tag at the original scaffold commit and the v1.0.0 release tag after CI passes.

### Added

- Capacity-aware evacuation route planning across origins, intersections, and shelters.
- Congestion-adjusted travel costs and runtime road close/open/congestion updates.
- Shared road throughput and shelter capacity enforcement with per-origin unserved-demand reporting.
- Validated scenario file format and a sample two-origin/two-shelter network.
- Strict quoted node-name parsing and overflow checks for congestion-adjusted road travel times, with regression tests.
- C++ unit tests, CMake/CTest build configuration, and GitHub Actions CI.
- Python convenience launcher and project, scenario-format, and operational-safety documentation.
