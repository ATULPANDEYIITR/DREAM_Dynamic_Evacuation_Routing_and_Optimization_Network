#!/usr/bin/env python3
"""End-to-end smoke tests for DREAM's GeoJSON import and route export."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path


def run(executable: Path, *arguments: str, expected: int = 0) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(
        [str(executable), *arguments],
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
    )
    if result.returncode != expected:
        raise AssertionError(
            f"command returned {result.returncode}, expected {expected}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: geojson_cli_smoke.py DREAM_EXECUTABLE")
    executable = Path(sys.argv[1]).resolve()
    document = {
        "type": "FeatureCollection",
        "features": [
            {
                "type": "Feature",
                "geometry": {"type": "Point", "coordinates": [77.0, 28.0]},
                "properties": {
                    "kind": "node", "id": "O1", "name": "North Origin",
                    "node_type": "ORIGIN", "demand": 75, "shelter_capacity": 0,
                },
            },
            {
                "type": "Feature",
                "geometry": {"type": "Point", "coordinates": [77.01, 28.0]},
                "properties": {
                    "kind": "node", "id": "S1", "name": "East Shelter",
                    "node_type": "SHELTER", "demand": 0, "shelter_capacity": 80,
                },
            },
            {
                "type": "Feature",
                "geometry": {"type": "LineString", "coordinates": [[77.0, 28.0], [77.005, 28.002], [77.01, 28.0]]},
                "properties": {
                    "kind": "road", "from": "O1", "to": "S1", "capacity": 75,
                    "travel_minutes": 12.5, "open": True, "congestion_factor": 1.0,
                },
            },
        ],
    }

    with tempfile.TemporaryDirectory(prefix="dream geojson ") as temporary_directory:
        root = Path(temporary_directory)
        source = root / "incident network.geojson"
        exported = root / "evacuation routes.geojson"
        source.write_text(json.dumps(document), encoding="utf-8")

        validation = run(executable, "--geojson", str(source), "--validate")
        assert "Nodes: 2" in validation.stdout
        assert "Roads: 1" in validation.stdout
        assert "Requested people: 75" in validation.stdout

        plan = run(executable, "--geojson", str(source), "--json")
        report = json.loads(plan.stdout)
        assert report["summary"]["requested_people"] == 75
        assert report["summary"]["evacuated_people"] == 75
        assert report["allocations"][0]["origin_id"] == "O1"
        assert report["allocations"][0]["shelter_id"] == "S1"

        run(executable, "--geojson", str(source), "--export-geojson", str(exported))
        exported_document = json.loads(exported.read_text(encoding="utf-8"))
        route_features = [
            feature for feature in exported_document["features"]
            if feature["properties"].get("kind") == "evacuation_route"
        ]
        assert len(route_features) == 1
        assert route_features[0]["properties"]["people"] == 75
        assert route_features[0]["geometry"]["type"] == "LineString"
        assert len(route_features[0]["geometry"]["coordinates"]) >= 2

        closed_plan = run(
            executable, "--geojson", str(source), "--close-edge", "O1", "S1", "--json"
        )
        closed_report = json.loads(closed_plan.stdout)
        assert closed_report["summary"]["evacuated_people"] == 0
        assert closed_report["summary"]["unserved_people"] == 75

        run(
            executable, "--geojson", str(source), "--export-geojson", str(source),
            expected=2,
        )
        assert json.loads(source.read_text(encoding="utf-8"))["type"] == "FeatureCollection"

        run(
            executable, "--scenario", str(source), "--geojson", str(source),
            expected=2,
        )

    print("DREAM GeoJSON CLI smoke tests passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
