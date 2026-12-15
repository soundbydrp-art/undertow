#!/bin/sh
# The voice against another revision's, float for float (app/tests/same.c): built with REV's dsp.c, dsp.h, mod.c and
# mod.h and with the working copy's, on one core and two; the same hashes, or it fails. For work on the render that
# should not change the sound.   tests/same_as.sh [REV]   (default HEAD)
set -e
cd "$(dirname "$0")/.."
rev="${1:-HEAD}"
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
mkdir "$t/rev"
for f in dsp.c dsp.h mod.c mod.h; do git show "$rev:app/$f" > "$t/rev/$f"; done
cc -O2 -std=c11 -DPLAT_HOST -DFM1B_CPU2=1 -I"$t/rev" -Ibase/include app/tests/same.c "$t/rev/dsp.c" "$t/rev/mod.c" \
    -lm -o "$t/then"
cc -O2 -std=c11 -DPLAT_HOST -DFM1B_CPU2=1 -Iapp -Ibase/include app/tests/same.c app/dsp.c app/mod.c -lm -o "$t/now"
status=0
for way in 0 1; do
    a=$("$t/then" $way)
    b=$("$t/now" $way)
    if [ "$a" = "$b" ]; then echo "the same as $rev, $((way + 1)) core(s): $b"
    else echo "DIFFERENT from $rev, $((way + 1)) core(s): $rev $a, now $b"; status=1; fi
done
exit $status
