#!/usr/bin/env python3
"""Replace the second local read-only lab CD after unmounting it in the guest."""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step07a"))
from lab import qmp, run_path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("node", choices=("switch", "a", "b"))
    parser.add_argument("current", type=run_path)
    parser.add_argument("replacement", type=run_path)
    parser.add_argument("--open-locked-tray", action="store_true",
                        help="use only after confirming the guest has unmounted the bundle")
    args = parser.parse_args()
    if not args.replacement.is_file() or args.replacement.stat().st_mode & 0o222:
        raise ValueError("expected a read-only bundle image")
    runtime = Path(json.loads((args.run / "runtime.json").read_text()))
    endpoint = runtime / f"{args.node}.qmp"
    if qmp(endpoint, "query-name") != {"name": f"rlab07a-{args.node}"}:
        raise ValueError("unexpected QMP guest")
    entries = [entry for entry in qmp(endpoint, "query-block")
               if entry["removable"] and entry.get("inserted", {}).get("ro")
               and entry["inserted"]["file"] == str(args.current)]
    if len(entries) != 1:
        raise ValueError("expected exactly one matching removable read-only image")
    if args.open_locked_tray:
        qmp(endpoint, "blockdev-open-tray", {"device": entries[0]["device"], "force": True})
    qmp(endpoint, "blockdev-change-medium", {"device": entries[0]["device"],
                                           "filename": str(args.replacement),
                                           "format": "raw", "read-only-mode": "read-only"})


if __name__ == "__main__":
    main()
