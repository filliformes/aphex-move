#!/bin/bash
# build.sh SRC_DIR OUT.so [x86|arm|asan]    (inside the analog-audit container: gcc + aarch64 cross + numpy). Same flags as scripts/build.sh.
set -e
case ${3:-x86} in arm) P=aarch64-linux-gnu-; X="";; asan) P=; X="-g -fsanitize=address,undefined -fno-omit-frame-pointer";; *) P=; X="";; esac
${P}gcc -O2 -shared -fPIC -ffast-math -Wall -Wno-unused -Wno-format $X -I$1/src/dsp -o $2 $1/src/dsp/aphex.c -lm
