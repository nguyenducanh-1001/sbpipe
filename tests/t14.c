#include "common.h"

static void body(void)
{
    int a = open(DEV0, O_RDWR | O_NONBLOCK);
    int b = open(DEV1, O_RDWR | O_NONBLOCK);
    char buf[16];

    REQUIRE(a >= 0 && b >= 0);
    CHECK(write(a, "aaa", 3) == 3);
    errno = 0;
    CHECK(read(b, buf, 16) == -1 && errno == EAGAIN);
    CHECK(write(b, "bbbbb", 5) == 5);
    CHECK(read(a, buf, 16) == 3 && !memcmp(buf, "aaa", 3));
    CHECK(read(b, buf, 16) == 5 && !memcmp(buf, "bbbbb", 5));

    fill(a);
    errno = 0;
    CHECK(write(a, "x", 1) == -1 && errno == EAGAIN);
    CHECK(write(b, "x", 1) == 1);
    CHECK(read(b, buf, 1) == 1);
    close(a);
    close(b);
}

int main(void)
{
    init_test("T14", "hai thiet bi doc lap");
    body();
    return finish_test();
}

