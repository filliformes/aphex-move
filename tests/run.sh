#!/bin/bash
# run.sh : every test of the repo, inside the analog-audit container with the repo at /w. Sections in parallel, then the assembled module.
cd /w/tests; export PYTHONDONTWRITEBYTECODE=1; T=$(mktemp -d); bad=0
for s in common control pitch audio esp ota k35 join; do ( gcc -O2 -ffast-math -Wall -Wextra -o $T/$s ${s}_check.c -lm 2>$T/$s.w && timeout 100 $T/$s > $T/$s.o; echo $? > $T/$s.r ) & done; wait
for s in common control pitch audio esp ota k35 join; do r=$(cat $T/$s.r); printf '%-8s %s  %s warnings, %s ok, %s FAIL\n' $s "$([ "$r" = 0 ] && echo passed || echo FAILED)" "$(grep -c warning $T/$s.w)" "$(grep -c '^ok' $T/$s.o)" "$(grep -c '^FAIL' $T/$s.o)"; [ "$r" = 0 ] || { bad=1; grep '^FAIL' $T/$s.o | head; head -5 $T/$s.w; }; done
bash build.sh /w $T/aphex.so || exit 1
(cd /w && python3 tests/ui_check.py) || bad=1
python3 engine_check.py $T/aphex.so || bad=1
exit $bad
