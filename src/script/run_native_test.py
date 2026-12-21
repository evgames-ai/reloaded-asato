#!/usr/bin/env python3
"""Keep a failing Windows test's native exit status in the CTest log."""

from pathlib import Path
import subprocess
import sys


if __name__ == "__main__":
    command = sys.argv[1:]
    result = subprocess.run(command, check=False)
    if result.returncode:
        status = result.returncode & 0xFFFFFFFF
        print(f"{Path(command[0]).name} failed with native status 0x{status:08X}.", file=sys.stderr)
        sys.exit(1)
