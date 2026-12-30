#!/bin/bash
# run.sh : every test of the repo, inside the analog-audit container with the repo at /w. Sections and the assembled module, all in parallel.
cd /w/tests; export PYTHONDONTWRITEBYTECODE=1; T=$(mktemp -d); bad=0
( bash build.sh /w $T/aphex.so && python3 engine_check.py $T/aphex.so ) > $T/engine.o 2>&1 & E=$!
for s in common control pitch audio esp ota k35 join; do ( gcc -O2 -ffast-math -Wall -Wextra -o $T/$s ${s}_check.c -lm 2>$T/$s.w && timeout 100 $T/$s > $T/$s.o; echo $? > $T/$s.r ) & P="$P $!"; done; wait $P
for s in common control pitch audio esp ota k35 join; do r=$(cat $T/$s.r); printf '%-8s %s  %s warnings, %s ok, %s FAIL\n' $s "$([ "$r" = 0 ] && echo passed || echo FAILED)" "$(grep -c warning $T/$s.w)" "$(grep -c '^ok' $T/$s.o)" "$(grep -c '^FAIL' $T/$s.o)"; [ "$r" = 0 ] || { bad=1; grep '^FAIL' $T/$s.o | head; head -5 $T/$s.w; }; done
(cd /w && python3 tests/ui_check.py) || bad=1
wait $E || bad=1; cat $T/engine.o
exit $bad
