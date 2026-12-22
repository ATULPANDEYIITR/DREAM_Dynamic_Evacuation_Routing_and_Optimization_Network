# DREAM progress

Updated: 2026-12-22

## Completed

- Verified original backup branch and tag `backup-before-agent` point to scaffold commit `7bbc1e8c06c5fd7ba2d1b22e19a036406041a069`.
- Published DREAM v1.0.0 at `v1.0.0`.
- Replaced greedy route-by-route assignment with a min-cost maximum-flow solver using successive shortest augmenting paths and Johnson potentials.
- Objective: maximize total evacuated demand first, then minimize total person-minutes among maximum-flow solutions.
- Modelled each undirected road with a single central capacity arc shared by both travel directions.
- Decomposed final integral flow into origin-to-shelter allocations and per-origin unserved demand.
- Added regression tests for global reassignment, shared road-gate capacity during reverse rerouting, and minimum total person-minutes.
- Updated README, scenario-format guide, PLAN, CHANGELOG, CLI planning note, and CI release workflow.
- Merged PR #1: https://github.com/ATULPANDEYIITR/DREAM_Dynamic_Evacuation_Routing_and_Optimization_Network/pull/1
- Optimizer merge commit: `e398d04144f685343d3a1cfcbbc983355ae18984`.
- Verified PR head `16e37670b294973046374dec4678d90b5da8a872` passed configure, build, CTest, CLI smoke tests, and Python syntax.
- Verified merged main CI run `51091001781` succeeded.
- Updated CMake project version and executable version to `1.1.0`; CI asserts `dream --version` equals `DREAM 1.1.0`.
- Published release commit: `e8498ae7b4217b96cbd47b2867c113155a369b3f` (`release: publish DREAM v1.1.0`).
- Created and verified tag `v1.1.0` at release commit `e8498ae7b4217b96cbd47b2867c113155a369b3f`.
- Verified backup tag `backup-before-agent` still points to original commit `7bbc1e8c06c5fd7ba2d1b22e19a036406041a069`.
- Published GitHub Release DREAM v1.1.0: https://github.com/ATULPANDEYIITR/DREAM_Dynamic_Evacuation_Routing_and_Optimization_Network/releases/tag/v1.1.0
- GitHub Actions run `51091544413` for the release commit completed successfully. Build/test, CTest, exact version assertion, CLI smoke tests, Python syntax, tag creation, and release creation all passed.

## Release contents

- Static min-cost maximum-flow optimization.
- Maximum evacuated population before minimum total person-minutes.
- Shared bidirectional road-capacity constraint.
- Congestion-weighted route costs and runtime road closures/updates.
- Origin and shelter capacity enforcement.
- Per-origin unserved-demand reporting.
- Input validation and ten-plus regression test groups.
- CMake/CTest build, GitHub Actions CI, and complete usage/model documentation.

## Model scope and assumptions

- Road and shelter capacities are integer totals per planning run, not hourly rates.
- The solver is globally optimal for the encoded static single-commodity flow model: maximum evacuated people, then minimum person-minutes.
- An undirected road has one shared capacity gate; capacity is not independently granted to each direction.
- It is not a time-expanded traffic model and does not include hazard propagation, vehicle fleets, turn restrictions, dynamic live feeds, or population-specific priorities.
- DREAM is not a certified emergency-response system. Scenario data and plans require independent domain validation before operational use.

## Remaining engineering work

- Performance benchmarking and scalability assessment on representative larger networks.
- Future domain-led enhancements: time-expanded routing, hazard-aware edge availability, data ingestion, demand priorities, and operational validation.

## Benchmark tooling milestone

- Added optional `dream_benchmark` target, disabled by default through `DREAM_BUILD_BENCHMARKS=OFF`.
- Benchmark creates a deterministic rectangular grid with four origins and four shelters; it reports network construction time, solver time, demand served, allocation count, and person-minutes.
- GitHub Actions configures the optional target and runs 12-by-12 and 40-by-40 synthetic-grid smoke/scaling benchmarks. This is a CI reproducibility check, not a performance SLA or representative production-scale benchmark.
- The main-merge 12-by-12 run recorded 426 microseconds for network construction and 515 microseconds for optimization on that runner; timing is environment-specific and should not be treated as a guarantee.
- Larger benchmark measurements remain a domain and environment-specific follow-up.

## Environment limitation

- A literal local clone was unavailable because outbound DNS resolution for `github.com` was blocked. GitHub Actions checked out the PR, merged main revision, and release revision on fresh runners and successfully built and tested the published source.