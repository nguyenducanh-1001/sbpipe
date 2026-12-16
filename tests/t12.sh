#!/bin/bash
echo "[T12] rmmod khi con file mo"
exec 3<>/dev/sbpipe0
if rmmod sbpipe 2>/tmp/t12_err.txt; then
    echo "[T12] FAIL: rmmod thanh cong khi file dang mo"
    exec 3>&-
    exit 1
fi
cat /tmp/t12_err.txt
exec 3>&-
sleep 0.2
if rmmod sbpipe; then
    echo "[T12] PASS"
    exit 0
fi
echo "[T12] FAIL: dong file roi van khong rmmod duoc"
exit 1
