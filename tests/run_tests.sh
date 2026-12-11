#!/bin/sh
# UNDERTOW's tests: the host simulator built and run through app/tests/basic.txt, and the voice's click test
# (app/tests/clicks.c); any failed check fails the run
set -e
cd "$(dirname "$0")/.."
python3 base/tools/build.py app --host
status=0
out=$(app/build/host/undertow_host app/tests/basic.txt app/build/host) || status=$?
echo "$out" | grep -v '^  ok' || true
echo "$out" | grep -c '^  ok' | sed 's/$/ checks passed/'
# the voice alone: clicks at note changes (app/tests/clicks.c)
cc -O2 -std=c11 -DPLAT_HOST -Iapp -Ibase/include app/tests/clicks.c app/dsp.c -lm -o app/build/host/clicks || status=1
app/build/host/clicks || status=1
if [ "$status" -ne 0 ] || echo "$out" | grep -q 'FAIL'; then
    echo "tests failed"
    exit 1
fi
