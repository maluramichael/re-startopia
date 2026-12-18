"""Run a command inside the memory limit of guard.py, with a time limit.

uv run tools/limited.py <process GB> <total GB> <timeout s> <command> [args...]
"""

import subprocess
import sys

from guard import limit

process_gb, total_gb, seconds = map(float, sys.argv[1:4])
limit(process_gb, total_gb)  # the job dies with this process, so a timeout takes the whole tree with it
sys.exit(subprocess.run(sys.argv[4:], stdin=subprocess.DEVNULL, timeout=seconds).returncode)
