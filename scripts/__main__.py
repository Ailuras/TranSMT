#!/usr/bin/env python3
"""Unified command-line entry point for TranSMT experiments."""

from __future__ import annotations

import importlib
import sys


COMMANDS = {
    "run": "scripts.experiments.run",
    "suite": "scripts.experiments.suite",
    "aggregate": "scripts.experiments.aggregate",
    "compare": "scripts.experiments.compare",
    "corpus": "scripts.experiments.corpus",
}


def print_help() -> None:
    print(
        """Usage: python3 -m scripts <command> [options]

Execution:
  run             run one named experiment
  suite           run the six TranSMT ablations

Analysis:
  aggregate       combine one or more configuration runs
  compare         derive paired configuration comparisons
  corpus          characterize the benchmark population
"""
    )


def main() -> int:
    if len(sys.argv) < 2 or sys.argv[1] in {"-h", "--help", "help"}:
        print_help()
        return 0
    command = sys.argv[1]
    module_name = COMMANDS.get(command)
    if module_name is None:
        print(f"error: unknown command {command!r}", file=sys.stderr)
        print_help()
        return 2
    module = importlib.import_module(module_name)
    sys.argv = [f"{sys.argv[0]} {command}", *sys.argv[2:]]
    result = module.main()
    return 0 if result is None else int(result)


if __name__ == "__main__":
    raise SystemExit(main())
