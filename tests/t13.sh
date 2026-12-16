#!/bin/bash
echo "[T13] go sach sau rmmod"
sleep 0.5
ok=1
grep -qw sbpipe /proc/devices && { echo "  con trong /proc/devices"; ok=0; }
[ -e /dev/sbpipe0 ] && { echo "  con /dev/sbpipe0"; ok=0; }
[ -e /dev/sbpipe1 ] && { echo "  con /dev/sbpipe1"; ok=0; }
[ -e /sys/class/sbpipe ] && { echo "  con /sys/class/sbpipe"; ok=0; }
lsmod | grep -qw sbpipe && { echo "  con trong lsmod"; ok=0; }
if [ $ok = 1 ]; then echo "[T13] PASS"; exit 0; fi
echo "[T13] FAIL"
exit 1
