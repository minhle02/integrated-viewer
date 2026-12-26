#!/bin/sh
# A script asset of helper-lab: it starts through /bin/sh.
echo "hello from $(pwd)"
echo "LAB_NAME is $LAB_NAME"
echo "a line of the error output" >&2
exit 3
