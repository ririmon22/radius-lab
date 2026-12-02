#!/usr/bin/env python3
"""Run one diagnostic or launch a background unit through a lab serial socket."""
import argparse
import json
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "step07a"))
from lab import NODES, exclusive_json, run_path
from verify import Console


def main():
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=run_path)
    parser.add_argument("node", choices=NODES)
    parser.add_argument("output", type=run_path)
    parser.add_argument("command")
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(args.output)
    runtime = Path(json.loads((args.run / "runtime.json").read_text()))
    console = Console(runtime / f"{args.node}.serial")
    try:
        console.login(args.run / args.node / "console-password")
        result = console.command(f"( {args.command} )")
        console.send("exit")
    finally:
        console.close()
    exclusive_json(args.output, result)
    print(result["output"])
    raise SystemExit(result["status"])


if __name__ == "__main__":
    main()
