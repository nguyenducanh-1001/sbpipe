#include "common.h"

static void body(void)
{
    char b[16], w[61], r[61];
    int fd = open(DEV0, O_RDWR | O_NONBLOCK);
    size_t rounds = 3 * CAP / 61 + 1, i;
    int k;

    REQUIRE(fd >= 0);
    CHECK(write(fd, "abcdef", 6) == 6);
    CHECK(read(fd, b, 4) == 4 && !memcmp(b, "abcd", 4));
    CHECK(read(fd, b, 16) == 2 && !memcmp(b, "ef", 2));
    errno = 0;
    CHECK(read(fd, b, 1) == -1 && errno == EAGAIN);

    for (i = 0; i < rounds; i++) {
        for (k = 0; k < 61; k++)
            w[k] = (char)((i * 7 + k) & 0xff);
        if (write(fd, w, 61) != 61 || read(fd, r, 61) != 61 ||
            memcmp(w, r, 61)) {
            INFO("wrap-around sai o vong %zu", i);
            CHECK(0);
            break;
        }
    }
    INFO("%zu vong ghi/doc 61B qua ring capacity=%zu", i, CAP);
    close(fd);
}

int main(void)
{
    init_test("T02", "read co du lieu: FIFO, xoa khoi buffer, wrap-around");
    body();
    return finish_test();
}
