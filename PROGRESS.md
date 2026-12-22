# DREAM progress

Updated: 2026-12-22

## Completed before this milestone

- Replaced the original initialization-only scaffold with the C++17 evacuation routing application.
- Added scenario validation, congestion and road closure updates, road and shelter capacities, CMake/CTest, sample data, documentation, and GitHub Actions.
- Published DREAM v1.0.0 and verified the `backup-before-agent` tag, `v1.0.0` tag, and GitHub release.
- Verified ten regression test groups with GitHub Actions on the v1.0.0 release.

## Current milestone: global min-cost maximum flow

- Created branch `feat/global-min-cost-flow` from main commit `36bebd37f69a29df60b2ccb4b9afe7a5fed1ac1d`.
- Replaced the greedy planner with a residual min-cost maximum-flow model using successive shortest augmenting paths and Johnson potentials.
- Represented every undirected road with one central capacity arc so opposing directions share the same throughput.
- Added flow decomposition into origin-to-shelter allocations and per-origin unserved demand.
- Added three regression test groups for global reassignment, shared capacity in opposite directions, and minimum total person-minutes.
- Updated README, architecture notes, changelog, and implementation plan to describe the new objective and assumptions.

## Verification status

- Changes are on the feature branch and awaiting pull-request CI verification.
- Do not merge or tag v1.1.0 until the branch configure, compile, CTest, and CLI smoke checks pass.
- Previous v1.0.0 release remains available and unchanged.

## Model scope and decisions

- Objective order: maximize total evacuated people, then minimize total person-minutes among maximum-flow solutions.
- Road capacities are shared across both directions and measured in people per planning run.
- Shelter capacities and origin demand remain integral people counts.
- Road cost is `travel_minutes × congestion_factor`; the model is static for one planning run.
- The solver is optimal only for the encoded static network model. It is not a time-expanded model and is not a certified emergency-response system.
- No live traffic feed, hazard propagation, fleet scheduling, turn restrictions, or demographic priority model is claimed.

## Remaining work

- Run PR CI and resolve any compiler or test failures.
- Review the final diff and validate route decomposition, residual rerouting, and shared road capacities.
- Merge only after successful checks.
- Publish v1.1.0 through the CI-gated release workflow and verify the tag and GitHub release.
- Future domain work: time-expanded networks, hazard-aware edge availability, demand priorities, robust data ingestion, and independent operational validation.
