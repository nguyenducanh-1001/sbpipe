#include "common.h"

static void body(void)
{
    int r = open(DEV0, O_RDONLY | O_NONBLOCK);
    int w = open(DEV0, O_WRONLY | O_NONBLOCK);
    char b[8];

    REQUIRE(r >= 0 && w >= 0);
    errno = 0;
    CHECK(read(r, b, 8) == -1 && errno == EAGAIN);
    fill(w);
    errno = 0;
    CHECK(write(w, "x", 1) == -1 && errno == EAGAIN);
    errno = 0;
    CHECK(write(w, "0123456789", 10) == -1 && errno == EAGAIN);
    close(r);
    close(w);
}

int main(void)
{
    init_test("T08", "O_NONBLOCK -> EAGAIN (read rong / write day)");
    body();
    return finish_test();
}

