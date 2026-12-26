# DREAM GeoJSON network format

DREAM 1.3.0 accepts a GeoJSON FeatureCollection as an alternative to the line-based .dream scenario format. GeoJSON is an additive geographic input layer: it creates the same dream::Network model used by the existing min-cost maximum-flow solver. Coordinates and road shapes are metadata; they do not replace or modify the optimization algorithm.

## Supported profile

The importer uses WGS84 longitude/latitude coordinates in decimal degrees and supports two feature kinds:

| Feature geometry | properties.kind | Required properties |
|---|---|---|
| Point | node | id, name, node_type, demand, shelter_capacity |
| LineString | road | from, to, capacity, and either travel_minutes or speed_kph |

Node node_type values are ORIGIN, INTERSECTION, and SHELTER. Demand and capacity use integer people-per-planning-run units and are checked by the same core network validation as .dream files.

A road may include open (boolean, default true) and congestion_factor (number at least 1.0, default 1.0). Road geometries need at least two positions. A position contains longitude, latitude, and optional numeric altitude; altitude is accepted but is not used for planning or emitted in the current 2D output.

Provide either travel_minutes or speed_kph, not both. When speed is supplied, DREAM calculates the LineString length with the haversine formula using a mean Earth radius of 6,371,008.8 metres, then derives minutes from that length and the supplied constant speed. This is a distance-based estimate, not a traffic observation. Use travel_minutes when a validated road travel-time estimate is available.

Road endpoint positions must be within 500 metres of the declared from and to nodes, allowing the LineString to be digitized in either direction. The importer rejects invalid coordinate ranges, duplicate JSON object keys, malformed GeoJSON, unknown node IDs, duplicate roads, invalid capacities, and unsupported geometry types. The input is limited to 64 MiB and 128 levels of JSON nesting.

## Example

The repository includes a synthetic example network at examples/demo.geojson. It is deliberately schematic and is not a surveyed road map or current operational data.

Validate and plan:

    ./build/dream --geojson examples/demo.geojson --validate
    ./build/dream --geojson examples/demo.geojson
    ./build/dream --geojson examples/demo.geojson --json

Windows PowerShell:

    .\build\Release\dream.exe --geojson examples\demo.geojson --validate
    .\build\Release\dream.exe --geojson examples\demo.geojson --json

Apply a road update and export the original network plus optimized route features:

    ./build/dream --geojson examples/demo.geojson --close-edge O1 J1 --export-geojson reports/evacuation-plan.geojson

--export-geojson requires --geojson input. The output is a GeoJSON FeatureCollection containing the node Points, road LineStrings, and one evacuation_route LineString per allocation. Route features include the origin, shelter, allocated people, route travel minutes, and ordered node path. Export refuses to overwrite the source GeoJSON file. It can be combined with --json and --output to produce both a machine-readable summary and a spatial plan; the two output paths must be different.

## Important model boundaries

GeoJSON import does not fetch OpenStreetMap or government mapping data, geocode addresses, infer road connectivity, calculate turn restrictions, or verify that a line represents a legally traversable road. The network is whatever the input FeatureCollection declares. Geometry is used for distance calculation when speed_kph is selected and for drawing the exported route. The optimizer continues to use the supplied/derived scalar travel time, road capacity, open/closed state, and congestion multiplier.

The model remains a static, undirected, shared-capacity planning model. It does not include live traffic, time-dependent congestion, one-way restrictions, turn penalties, vehicles, hazard propagation, elevation effects, population vulnerability, or uncertainty. Validate the geometry, road attributes, demand, shelter capacities, and route output with qualified local authorities before operational use. DREAM is not certified emergency-management software.
