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
# 0.2's store under this build (app/tests/migrate2.txt): 0.2's shorter patches, as they were saved
mig=$(FM1B_FLASH=app/tests/ut02-store.img app/build/host/undertow_host app/tests/migrate2.txt \
      app/build/host/migrate2 2>&1) || status=1
if echo "$mig" | grep -q 'FAIL'; then echo "$mig" | grep 'FAIL'; status=1; fi
echo "0.2's store: $(echo "$mig" | grep -c '^  ok') checks"
# 0.2.7's store under this build (app/tests/migrate3.txt): 0.2.7's patches, every effect off
mig=$(FM1B_FLASH=app/tests/ut03-store.img app/build/host/undertow_host app/tests/migrate3.txt \
      app/build/host/migrate3 2>&1) || status=1
if echo "$mig" | grep -q 'FAIL'; then echo "$mig" | grep 'FAIL'; status=1; fi
echo "0.2.7's store: $(echo "$mig" | grep -c '^  ok') checks"
# the voice alone: clicks at note changes (app/tests/clicks.c), and the movement (app/tests/movement.c)
cc -O2 -std=c11 -DPLAT_HOST -Iapp -Ibase/include app/tests/clicks.c app/dsp.c app/mod.c -lm -o app/build/host/clicks \
    || status=1
app/build/host/clicks || status=1
cc -O2 -std=c11 -DPLAT_HOST -Iapp -Ibase/include app/tests/movement.c app/dsp.c app/mod.c -lm \
    -o app/build/host/movement || status=1
app/build/host/movement > app/build/host/movement.txt || { cat app/build/host/movement.txt; status=1; }
tail -1 app/build/host/movement.txt
# the render on two cores (app/tests/cores.c): the same sound as one core, to the bit, however the second core behaves
cc -O2 -std=c11 -DPLAT_HOST -DFM1B_CPU2=1 -Iapp -Ibase/include app/tests/cores.c app/dsp.c app/mod.c -lm \
    -o app/build/host/cores || status=1
one=$(app/build/host/cores 0)
for way in 1 2 3; do
    two=$(app/build/host/cores $way)
    if [ "$two" != "$one" ]; then echo "FAIL two cores, way $way: $two, one core: $one"; status=1; fi
done
echo "two cores: the same sound as one, 3 ways ($one)"
if [ "$status" -ne 0 ] || echo "$out" | grep -q 'FAIL'; then
    echo "tests failed"
    exit 1
fi
