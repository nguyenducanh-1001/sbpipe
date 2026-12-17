# sbpipe

Character device kiểu pipe cho Linux (`/dev/sbpipe0`, `/dev/sbpipe1`), phát triển từ `simplebuf.c`. Mỗi thiết bị có ring buffer, mutex và wait queue riêng; hỗ trợ nhiều reader/writer đồng thời, `O_NONBLOCK`, `poll()`; `write()` ≤ 64 byte là nguyên tử.

Bài tập lớn cuối học phần Lập trình điều khiển thiết bị, HK I 2026–2027.

## Cấu trúc

```
sbpipe/
├── .gitignore
├── sbpipe.c        driver
├── Makefile
├── run_all.sh      build + nạp module + chạy toàn bộ test + rmmod
├── tests/
│   ├── common.h    hàm dùng chung (drain, fill, thread, watchdog 30s)
│   ├── t01..t11.c, t14.c, t16.c   test C (pthread)
│   └── t12.sh, t13.sh, t15.sh     test shell (rmmod, gỡ sạch, dmesg)
├── logs/           log chạy test (run_all.sh tạo)
└── README.md
```

## Biên dịch và nạp module

```bash
make
sudo insmod sbpipe.ko                  # capacity mặc định 4096
sudo insmod sbpipe.ko capacity=256     # tuỳ chọn, tối thiểu 64
ls -l /dev/sbpipe*
sudo rmmod sbpipe
```

## Chạy test

Toàn bộ (build, nạp module, T01–T16, T12, T13, T15, rmmod):

```bash
chmod +x run_all.sh
sudo ./run_all.sh 2>&1 | tee logs/run_final.txt; echo "exit=${PIPESTATUS[0]}"
STRESS_SECS=10 sudo ./run_all.sh       # rút ngắn T16 khi chạy thử (mặc định: 60s)
```

Mã thoát 0 khi tất cả đạt. Log `dmesg` lưu ở `logs/dmesg_final.txt`. `run_all.sh` kết thúc bằng `rmmod`, nên module không còn nạp sau khi chạy xong.

Chạy riêng một test (module phải đang nạp):

```bash
sudo insmod sbpipe.ko
mkdir -p tests/bin
gcc -O2 -Wall -Wextra -pthread -o tests/bin/t07 tests/t07.c && sudo ./tests/bin/t07
sudo ./tests/bin/t16 10                # stress 10 giây
```

Thứ tự chạy trong `run_all.sh`: T01 T02 T03 T08 T10 T11 T14 T04 T05 T06 T09 T07, T16, T12, T13, T15.

## Danh sách test

| Mã | Nội dung |
|---|---|
| T01 | `lseek` → `ESPIPE` |
| T02 | `read` có dữ liệu: FIFO, xóa khỏi buffer, wrap-around |
| T03 | `write` còn chỗ: lưu tối đa, trả số byte đã lưu |
| T04 | `read` ngủ khi rỗng, còn writer |
| T05 | `read` trả 0 khi hết writer |
| T06 | `write` ngủ khi đầy |
| T07 | `write` ≤ 64 byte nguyên tử (4 writer, 2 reader) |
| T08 | `O_NONBLOCK` → `EAGAIN` |
| T09 | signal khi đang ngủ → `EINTR` (`-ERESTARTSYS`) |
| T10 | con trỏ user sai → `EFAULT`, buffer không đổi |
| T11 | `poll()` đúng `POLLIN`/`POLLOUT`, đánh thức poll |
| T12 | `rmmod` bị từ chối khi còn file mở |
| T13 | gỡ module không để lại `/proc/devices`, `/dev`, `/sys/class` |
| T14 | hai thiết bị độc lập |
| T15 | `dmesg` không có BUG/WARNING/Oops |
| T16 | stress 4 writer + 4 reader, ≥ 60 giây, dữ liệu tự kiểm chứng |

## Chứng minh test bắt được lỗi

Build driver cố ý bỏ lock (`sb_lock`/`sb_unlock` thành no-op):

```bash
sudo EXTRA=-DSBPIPE_BUG_NOLOCK ./run_all.sh 2>&1 | tee logs/run_nolock.txt
```

T07 và T16 phải FAIL (hoặc treo và in `TIMEOUT`). Bản lỗi có thể gây oops trong kernel; chạy trên VM, lưu log riêng và khởi động lại VM nếu cần. Chạy lại không có `EXTRA` để trở về bản đúng trước khi chạy lần cuối.

## Ghi chú thiết kế

- `dev->lock` là mutex (vì `copy_to_user`/`copy_from_user` có thể ngủ) bảo vệ `buf`, `head`, `count`, `readers`, `writers`.
- Reader/writer nhả lock trước `wait_event_interruptible`, lấy lại lock rồi kiểm tra lại điều kiện; `wake_up` gọi sau khi nhả lock.
- `write` với `len ≤ 64` chỉ chạy khi đủ chỗ cho cả khối; `len > 64` ghi tối đa số byte còn chỗ.
- `lseek` trả `ESPIPE` nhờ `stream_open()` trong `open`.
