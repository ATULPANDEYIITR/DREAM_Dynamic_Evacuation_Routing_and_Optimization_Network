# DREAM JSON output contract

DREAM can emit a machine-readable evacuation plan with:

```bash
./build/dream --scenario examples/demo.dream --json
```

The command writes exactly one JSON document to standard output. Diagnostics remain on standard error. A successful plan exits with status 0; invalid options, unreadable scenarios, invalid scenario data, and planning errors return a non-zero status.

## Scenario preflight

Run `dream --scenario FILE --validate` to parse the scenario, apply the requested runtime road updates, and report node, road, origin, shelter, and total-demand counts without running the optimizer. This is a format/configuration check, not a data-quality or operational safety certification. `--validate` cannot be combined with `--json` or `--output`.

## Contract versioning

- schema_version identifies the JSON data contract and is currently 1.0.
- version identifies the DREAM executable build (currently 1.2.0 on this development branch).
- The JSON Schema is checked in at dream-output.schema.json.
- A breaking change to the report structure requires a schema-version change. Adding optional fields can remain within the same schema version when the schema is updated compatibly.

## Fields

| Field | Meaning |
|---|---|
| schema_version | Version of this report contract. |
| application | Constant application identifier, DREAM. |
| version | Executable version. |
| scenario | Scenario path supplied to the CLI. |
| model.objective | Maximum evacuation first, then minimum total person-minutes. |
| model.road_topology | Undirected roads with shared capacity in both directions. |
| model.capacity_unit | Road and shelter capacity unit: people per planning run. |
| summary.requested_people | Total demand across all origin nodes. |
| summary.evacuated_people | Total people assigned to shelter routes. |
| summary.unserved_people | Requested minus evacuated people. |
| allocations | Origin-to-shelter assignments, each with people, travel minutes, and node-ID path. |
| unserved_demand | Positive unserved count keyed by origin ID; empty when all demand is served. |
| safety_notice | Operational limitation notice included with every successful report. |

## Invariants

Consumers should verify these invariants before using the report:

1. requested_people = evacuated_people + unserved_people.
2. The sum of allocations[*].people equals evacuated_people.
3. The sum of values in unserved_demand equals unserved_people.
4. Every allocation path starts at its origin_id and ends at its shelter_id.
5. Every allocation has a positive integer people value and a finite positive travel_minutes value.
6. Road and shelter capacities are totals for this planning run, not hourly rates.

The schema validates structure and basic value constraints. It cannot prove that a scenario reflects real road conditions, that a plan is safe, or that a real shelter can receive the assigned population.

## Example integration

Pretty-print a report:

```bash
./build/dream --scenario examples/demo.dream --json | python -m json.tool
```

Read the summary with Python:

```python
import json
import subprocess

completed = subprocess.run(
    ["./build/dream", "--scenario", "examples/demo.dream", "--json"],
    check=True,
    capture_output=True,
    text=True,
)
report = json.loads(completed.stdout)
print(report["summary"]["evacuated_people"])
```

Keep standard output and standard error separate. Do not parse human-readable output when the --json option is available.
