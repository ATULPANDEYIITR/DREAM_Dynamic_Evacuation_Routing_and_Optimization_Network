# DREAM implementation plan

## Project purpose

Build a C++17 command-line evacuation planner that assigns origin demand to shelters over a road network while respecting road closures, congestion-adjusted travel costs, road throughput, and shelter capacity. The planner exposes unserved demand and validates scenario inputs.

## Definition of done

- [x] Replace the initialization-only program with a working evacuation planning engine.
- [x] Support multiple origins, intersections, and shelters.
- [x] Route over an undirected graph using congestion-adjusted shortest paths.
- [x] Apply runtime road closure, reopening, and congestion updates.
- [x] Enforce shared road capacity and shelter capacity for each planning run.
- [x] Report every unserved person by origin.
- [x] Replace greedy allocation with min-cost maximum flow that maximizes evacuated people before minimizing total person-minutes.
- [x] Enforce undirected road capacity as one shared constraint across both travel directions.
- [x] Add regression tests proving global reassignment, shared bidirectional capacity, and minimum total person-minutes.
- [x] Reject malformed scenarios and invalid dynamic updates with actionable errors.
- [x] Add unit tests for core routing, capacity, parser, failure cases, and min-cost maximum-flow optimality.
- [x] Provide a sample scenario and complete setup, usage, configuration, architecture, and troubleshooting documentation.
- [x] Add reproducible CMake/CTest GitHub Actions CI.
- [x] Keep build output, local environment files, and Python caches out of version control.
- [x] Build and test the published source in the available local and GitHub Actions environments.
- [x] Create the backup-before-agent tag at the original scaffold commit and the v1.0.0 release tag after CI passes.
- [x] Synchronize the CMake project and executable version to v1.1.0 and assert the version in CI.
- [x] Add an optional synthetic-grid benchmark for separate network-build and optimization timings.
- [x] Compile and smoke-test the optional benchmark target in GitHub Actions.
- [x] Run benchmark CI on both 12-by-12 and 40-by-40 synthetic grids.
- [x] Publish the v1.1.0 release and verify its tag, GitHub release, and release workflow.
- [x] Add GeoJSON Point/LineString import with WGS84 validation and conversion into the unchanged optimizer network.
- [x] Derive travel minutes from geodesic length and explicit constant road speed when no travel_minutes value is supplied.
- [x] Export optimized allocations to route LineStrings while retaining source node and road features.
- [x] Add GeoJSON unit, CLI, Linux container, Linux/GCC, and Windows/MSVC CI coverage.

## Prioritized milestones

1. **Core engine:** validated network model, scenario parser, residual capacities, min-cost maximum flow with shared undirected road capacities. Complete.
2. **Verification:** CTest coverage, CLI smoke tests, compiler warnings, and sample scenario execution. Complete.
3. **Delivery:** CMake build, GitHub Actions CI, user documentation, change log, progress tracking, and clean ignore rules. Complete.
4. **Release readiness:** backup-before-agent, v1.0.0, and v1.1.0 tags are verified; GitHub releases v1.0.0 and v1.1.0 are published. Complete.
5. **Performance tooling:** reproducible synthetic-grid benchmark and CI smoke tests at 12-by-12 and 40-by-40. Complete; representative local-network benchmarking remains open.
6. **Geospatial layer:** GeoJSON network import, WGS84 and geometry checks, optional speed-derived travel times, and route export around the existing solver. Implemented in DREAM 1.3.0; authoritative local map/data validation remains open.

## Engineering decisions

- Use standard-library-only C++17 to keep the program buildable without external dependencies or paid services.
- Use a text scenario format rather than binding the core engine to a JSON library or external API.
- Treat road and shelter capacities as people per planning run, not rates per hour.
- Use min-cost maximum flow on a static network model. Maximize total evacuated demand first, then minimize person-minutes; document the model boundaries and do not claim time-dependent or real-world operational optimality.
- Keep the project as a local command-line application; no web service or hosted deployment is implied by the repository.
