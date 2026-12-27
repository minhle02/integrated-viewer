#!/usr/bin/env python3
"""The helper of helper-example: it gives back each line in capitals.

The end of the input ends it. Each line of the error output goes to the log of
the plugin.
"""

import sys

for line in sys.stdin:
    print(line.rstrip("\n").upper(), flush=True)
print("helper.py: end of input", file=sys.stderr)
