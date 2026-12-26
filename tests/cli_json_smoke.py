"""End-to-end checks for DREAM's machine-readable command-line output."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path


def run(command: list[str], expected_code: int = 0) -> subprocess.CompletedProcess[str]:
    completed = subprocess.run(command, capture_output=True, text=True, check=False)
    if completed.returncode != expected_code:
        raise AssertionError(
            f"Expected exit code {expected_code}, got {completed.returncode}.\n"
            f"Command: {command!r}\nstdout:\n{completed.stdout}\nstderr:\n{completed.stderr}"
        )
    return completed


def load_report(executable: str, scenario: Path, *extra: str) -> dict[str, object]:
    completed = run([executable, "--scenario", str(scenario), *extra, "--json"])
    try:
        report = json.loads(completed.stdout)
    except json.JSONDecodeError as error:
        raise AssertionError(f"CLI stdout was not one valid JSON document: {error}") from error
    if not isinstance(report, dict):
        raise AssertionError("JSON report root must be an object")
    return report


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: cli_json_smoke.py PATH_TO_DREAM_EXECUTABLE")

    executable = str(Path(sys.argv[1]).resolve())
    root = Path(__file__).resolve().parents[1]
    schema = json.loads((root / "docs" / "dream-output.schema.json").read_text(encoding="utf-8"))

    with tempfile.TemporaryDirectory(prefix="dream-json-") as temporary_directory:
        scenario = Path(temporary_directory) / "scenario with spaces.dream"
        origin_id = 'O"\\1'
        scenario.write_text(
            f'NODE {origin_id} "North \\"Ward\\"" ORIGIN 7 0\n'
            'NODE J1 "Junction" INTERSECTION 0 0\n'
            'NODE S1 "Shelter" SHELTER 0 7\n'
            f'EDGE {origin_id} J1 2.5 7 OPEN 1.2\n'
            'EDGE J1 S1 3.0 7 OPEN 1.0\n',
            encoding="utf-8",
        )

        report = load_report(executable, scenario)
        required = set(schema["required"])
        if set(report) != required:
            raise AssertionError(f"Report keys do not match schema: {set(report)!r} != {required!r}")
        if report["schema_version"] != "1.0" or report["application"] != "DREAM":
            raise AssertionError("Unexpected application or JSON schema version")
        if report["scenario"] != str(scenario):
            raise AssertionError("Scenario paths containing spaces must round-trip unchanged")
        if not str(report["version"]).startswith("1.2.0"):
            raise AssertionError(f"Unexpected executable version: {report['version']!r}")

        model = report["model"]
        summary = report["summary"]
        allocations = report["allocations"]
        unserved = report["unserved_demand"]
        if not isinstance(model, dict) or set(model) != {"objective", "road_topology", "capacity_unit"}:
            raise AssertionError("Model metadata does not match the output contract")
        if not isinstance(summary, dict):
            raise AssertionError("Summary must be an object")
        if set(summary) != {"requested_people", "evacuated_people", "unserved_people"}:
            raise AssertionError("Summary keys do not match the output contract")
        if not isinstance(allocations, list) or not isinstance(unserved, dict):
            raise AssertionError("Allocations must be an array and unserved_demand must be an object")
        if summary["requested_people"] != 7 or summary["evacuated_people"] != 7:
            raise AssertionError(f"Unexpected sample totals: {summary!r}")
        if summary["requested_people"] != summary["evacuated_people"] + summary["unserved_people"]:
            raise AssertionError("Requested, evacuated, and unserved totals are inconsistent")
        if sum(item["people"] for item in allocations) != summary["evacuated_people"]:
            raise AssertionError("Allocation totals do not match evacuated people")
        if sum(unserved.values()) != summary["unserved_people"]:
            raise AssertionError("Per-origin unserved totals do not match the summary")
        if len(allocations) != 1:
            raise AssertionError("The one-origin test scenario should produce one route allocation")

        allocation = allocations[0]
        if set(allocation) != {"origin_id", "shelter_id", "people", "travel_minutes", "path"}:
            raise AssertionError("Allocation keys do not match the output contract")
        if allocation["origin_id"] != origin_id or allocation["shelter_id"] != "S1":
            raise AssertionError("Quoted and escaped identifiers must round-trip through JSON")
        if allocation["people"] != 7 or allocation["path"][0] != origin_id or allocation["path"][-1] != "S1":
            raise AssertionError("Route allocation does not match its endpoints or demand")
        if abs(allocation["travel_minutes"] - 6.0) > 1e-9:
            raise AssertionError("Congestion-adjusted route time is incorrect")

        closed_report = load_report(executable, scenario, "--close-edge", origin_id, "J1")
        closed_summary = closed_report["summary"]
        if closed_summary["evacuated_people"] != 0 or closed_summary["unserved_people"] != 7:
            raise AssertionError("Runtime road closures must be reflected in JSON results")
        if closed_report["allocations"] != [] or closed_report["unserved_demand"] != {origin_id: 7}:
            raise AssertionError("Closed-road report must expose unserved demand and no allocations")

        help_output = run([executable, "--help"])
        if "--json" not in help_output.stdout:
            raise AssertionError("CLI help must document --json")
        version_output = run([executable, "--version"])
        if version_output.stdout.strip() != "DREAM 1.2.0":
            raise AssertionError(f"Unexpected --version output: {version_output.stdout!r}")

    print("DREAM CLI JSON integration tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
