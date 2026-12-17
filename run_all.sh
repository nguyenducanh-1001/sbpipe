#!/bin/bash
set -u
cd "$(dirname "$0")"
[ "$(id -u)" = 0 ] || { echo "Chay bang root: sudo ./run_all.sh"; exit 1; }
mkdir -p logs tests/bin
fail=0
ORDER="t01 t02 t03 t08 t10 t11 t14 t04 t05 t06 t09 t07"

echo "== Nen tang =="
echo "uname -r : $(uname -r)"
echo "nproc    : $(nproc)"
date

make clean all EXTRA="${EXTRA:-}" || exit 1
for t in $ORDER; do
    gcc -O2 -Wall -Wextra -pthread -o tests/bin/$t tests/$t.c || exit 1
done
gcc -O2 -Wall -Wextra -pthread -o tests/bin/t16 tests/t16.c || exit 1

rmmod sbpipe 2>/dev/null
dmesg -C
insmod sbpipe.ko || exit 1
sleep 0.5
ls -l /dev/sbpipe*
grep sbpipe /proc/devices

for t in $ORDER; do
    ./tests/bin/$t || { echo "FAIL $t (exit $?)"; fail=1; }
done

./tests/bin/t16 "${STRESS_SECS:-60}" || { echo "FAIL t16 (exit $?)"; fail=1; }

for t in t12 t13 t15; do
    bash tests/$t.sh || fail=1
done

[ $fail = 0 ] && echo "TONG KET: TAT CA DAT" || echo "TONG KET: CO TEST KHONG DAT"
exit $fail
