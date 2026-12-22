# DREAM scenario file format

A scenario is a UTF-8 text file containing one record per line. Blank lines and lines whose first non-whitespace character is `#` are ignored. Records are case-sensitive and must use the uppercase keywords and types shown below. Inline comments are not supported.

## Node record

```text
NODE <id> "<display name>" <type> <demand> <shelter_capacity>
```

- `id`: unique, non-empty token without whitespace.
- `display name`: non-empty quoted string. Spaces are allowed.
- `type`: `ORIGIN`, `INTERSECTION`, or `SHELTER`.
- `demand`: positive integer for an origin; otherwise `0`.
- `shelter_capacity`: positive integer for a shelter; otherwise `0`.

Examples:

```text
NODE O1 "North Ward" ORIGIN 120 0
NODE J1 "Central Junction" INTERSECTION 0 0
NODE S1 "Civic Shelter" SHELTER 0 150
```

Every scenario must contain at least one origin and one shelter.

## Road record

```text
EDGE <from_id> <to_id> <travel_minutes> <capacity_people> <status> <congestion_factor>
```

- `from_id` and `to_id`: IDs of two different declared nodes.
- `travel_minutes`: finite number greater than zero.
- `capacity_people`: positive integer, representing the maximum people that can use this road during one planning run.
- `status`: `OPEN` or `CLOSED`.
- `congestion_factor`: finite number greater than or equal to `1.0`; it multiplies base travel time. The effective travel time must remain representable as a finite number.

Roads are undirected. A pair of nodes can have only one road. The file must not repeat an edge in reverse order.

Example:

```text
EDGE O1 J1 8.0 100 OPEN 1.0
EDGE J1 S1 7.5 80 CLOSED 1.4
```

## Validation

The parser rejects unquoted or empty node display names, duplicate IDs, missing endpoints, duplicate or self-loop roads, invalid node-type quantities, non-positive or non-finite travel times, non-positive capacities, invalid statuses, congestion factors below `1.0`, effective travel-time overflow, unknown record types, and trailing fields. Errors identify the source path and line number when they occur in a record.

All capacities are planning-run totals. They are not hourly rates. The optimizer treats each road's capacity as one shared limit across both directions. It maximizes the total number evacuated, then minimizes total person-minutes for the static network in the scenario. The application assumes roads are bidirectional and that the input network accurately represents the current operating conditions.
