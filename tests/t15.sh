#!/bin/bash
echo "[T15] dmesg khong co oops/BUG/WARNING"
mkdir -p logs
dmesg > logs/dmesg_final.txt
if grep -Ei 'BUG|WARNING|Oops|lockdep|Call Trace|KASAN' logs/dmesg_final.txt; then
    echo "[T15] FAIL"
    exit 1
fi
echo "[T15] PASS"
exit 0
