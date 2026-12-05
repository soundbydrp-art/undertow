#!/bin/sh
# UNDERTOW's tests: the host simulator built and run through app/tests/basic.txt; any failed check fails the run
set -e
cd "$(dirname "$0")/.."
python3 base/tools/build.py app --host
status=0
out=$(app/build/host/undertow_host app/tests/basic.txt app/build/host) || status=$?
echo "$out" | grep -v '^  ok' || true
echo "$out" | grep -c '^  ok' | sed 's/$/ checks passed/'
if [ "$status" -ne 0 ] || echo "$out" | grep -q 'FAIL'; then
    echo "tests failed"
    exit 1
fi
