# DREAM progress

Updated: 2026-12-22

## Completed

- Verified the original backup branch and `backup-before-agent` tag point to the scaffold commit `7bbc1e8c06c5fd7ba2d1b22e19a036406041a069`.
- Published and verified DREAM v1.0.0 at tag `v1.0.0`.
- Replaced the greedy route-by-route planner with min-cost maximum flow using successive shortest augmenting paths and Johnson potentials.
- The optimizer maximizes total evacuated demand first, then minimizes total person-minutes among maximum-flow solutions.
- Modelled each undirected road with one central capacity arc shared by traffic entering from either endpoint.
- Decomposed the final integral flow into origin-to-shelter allocations and per-origin unserved demand.
- Added regression tests for reassignment to increase throughput, shared road-gate capacity when reversing flow, and minimum total person-minutes.
- Updated README, scenario format guide, plan, changelog, CLI planning note, and release workflow.
- Merged PR #1: https://github.com/ATULPANDEYIITR/DREAM_Dynamic_Evacuation_Routing_and_Optimization_Network/pull/1
- Merge commit: `e398d04144f685343d3a1cfcbbc983355ae18984`.
- Verified GitHub Actions PR head `16e37670b294973046374dec4678d90b5da8a872` passed configure, build, CTest, CLI smoke tests, and Python syntax.
- Verified the merged `main` commit passed GitHub Actions run `51091001781`.

## Current release milestone

- The `v1.1.0` changelog entry is prepared.
- CMake project version and executable version are synchronized at `1.1.0`.
- The release CI smoke check asserts the executable prints exactly `DREAM 1.1.0`.
- The GitHub Actions release workflow now derives the version tag from a commit message of the form `release: publish DREAM vX.Y.Z`.
- The release workflow only publishes after the main-branch build-and-test job succeeds. Existing tags are checked and never moved.
- Next: create the `release: publish DREAM v1.1.0` commit, verify CI, and confirm the v1.1.0 tag and GitHub release.

## Model scope and assumptions

- Road and shelter capacities are integer totals per planning run, not hourly rates.
- The optimizer is globally optimal for the encoded static single-commodity flow model: maximum evacuated people, then minimum person-minutes.
- An undirected road has one shared capacity gate; the same capacity is not independently granted to each direction.
- It is not a time-expanded traffic model and does not include hazard propagation, vehicle fleets, turn restrictions, dynamic live feeds, or population-specific priorities.
- DREAM is not a certified emergency-response system; scenario data and plans require independent domain validation before operational use.

## Outstanding work

- Publish and verify GitHub release `v1.1.0`.
- Performance benchmark and scalability assessment on representative larger networks.
- Future domain-led enhancements: time-expanded routing, hazard-aware edge availability, data ingestion, and operational validation.

## Environment limitation

- A literal local clone is still unavailable from this execution environment because outbound DNS resolution for `github.com` is blocked. GitHub Actions checked out the PR and main merge revisions in fresh runners and built and tested them successfully.