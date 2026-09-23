"""Verify the global blueprint plugin installation for a UE4.27 project."""

from __future__ import annotations

import sys

from blueprint_setup import discover_project, main as setup_main


if __name__ == "__main__":
    arguments = sys.argv[1:]
    if "-Verify" not in arguments and "--verify" not in arguments:
        arguments.append("-Verify")
    if "-Project" not in arguments and "--project" not in arguments:
        arguments = ["-Project", str(discover_project()), *arguments]
    raise SystemExit(setup_main(arguments))
