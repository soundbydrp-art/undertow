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
# 0.1's store under this build (app/tests/migrate.txt)
mig=$(FM1B_FLASH=app/tests/ut01-store.img app/build/host/undertow_host app/tests/migrate.txt app/build/host/migrate \
      2>&1) || status=1
if echo "$mig" | grep -q 'FAIL'; then echo "$mig" | grep 'FAIL'; status=1; fi
echo "migration from 0.1's store: $(echo "$mig" | grep -c '^  ok') checks"
# the voice alone: clicks at note changes (app/tests/clicks.c), and the movement (app/tests/movement.c)
cc -O2 -std=c11 -DPLAT_HOST -Iapp -Ibase/include app/tests/clicks.c app/dsp.c app/mod.c -lm -o app/build/host/clicks \
    || status=1
app/build/host/clicks || status=1
cc -O2 -std=c11 -DPLAT_HOST -Iapp -Ibase/include app/tests/movement.c app/dsp.c app/mod.c -lm \
    -o app/build/host/movement || status=1
app/build/host/movement > app/build/host/movement.txt || { cat app/build/host/movement.txt; status=1; }
tail -1 app/build/host/movement.txt
if [ "$status" -ne 0 ] || echo "$out" | grep -q 'FAIL'; then
    echo "tests failed"
    exit 1
fi
