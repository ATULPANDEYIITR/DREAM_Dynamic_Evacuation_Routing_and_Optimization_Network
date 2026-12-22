# Changelog

All notable project changes are recorded here.

## [1.0.0] - 2026-12-22

### Added

- Capacity-aware evacuation route planning across origins, intersections, and shelters.
- Congestion-adjusted travel costs and runtime road close/open/congestion updates.
- Shared road throughput and shelter capacity enforcement with per-origin unserved-demand reporting.
- Validated scenario file format and a sample two-origin/two-shelter network.
- Strict quoted node-name parsing and overflow checks for congestion-adjusted road travel times, with regression tests.
- C++ unit tests, CMake/CTest build configuration, and GitHub Actions CI.
- Python convenience launcher and project, scenario-format, and operational-safety documentation.
