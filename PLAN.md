# DREAM implementation plan

## Project purpose

Build a C++17 command-line evacuation planner that assigns origin demand to shelters over a road network while respecting road closures, congestion-adjusted travel costs, road throughput, and shelter capacity. The planner must expose unserved demand and validate scenario inputs.

## Definition of done

- [x] Replace the initialization-only program with a working evacuation planning engine.
- [x] Support multiple origins, intersections, and shelters.
- [x] Route over an undirected graph using congestion-adjusted shortest paths.
- [x] Apply runtime road closure, reopening, and congestion updates.
- [x] Enforce shared road capacity and shelter capacity for each planning run.
- [x] Report every unserved person by origin.
- [x] Reject malformed scenarios and invalid dynamic updates with actionable errors.
- [x] Add unit tests for core routing, capacity, parser, and failure cases.
- [x] Provide a sample scenario and complete setup, usage, configuration, architecture, and troubleshooting documentation.
- [x] Add reproducible CMake/CTest GitHub Actions CI.
- [x] Keep build output, local environment files, and Python caches out of version control.
- [x] Build and test the checked-out source in the available local execution environment.
- [ ] Verify the pushed revision's GitHub Actions run is green.
- [ ] Create a release tag (the available GitHub connection in this session does not expose tag creation).

## Prioritized milestones

1. **Core engine:** validated network model, scenario parser, Dijkstra routing, residual capacities, deterministic greedy assignment.
2. **Verification:** focused CTest coverage, CLI smoke tests, compiler warnings, and sample scenario execution.
3. **Delivery:** CMake build, GitHub Actions CI, user documentation, change log, progress tracking, and clean ignore rules.
4. **Release readiness:** inspect the remote CI result and create a release tag when tag creation is available.

## Engineering decisions

- Use standard-library-only C++17 to keep the program buildable without external dependencies or paid services.
- Use a text scenario format rather than binding the core engine to a JSON library or external API.
- Treat road and shelter capacities as people per planning run, not rates per hour.
- Use a deterministic greedy capacity-aware assignment heuristic and document that it is not a globally optimal multi-commodity optimizer.
- Keep the project as a local command-line application; no web service or hosted deployment is implied by the current repository.
