#include "common.h"

static void body(void)
{
    int fd = open(DEV0, O_RDWR | O_NONBLOCK);
    char *big = malloc(CAP + 1000), tmp[16];
    ssize_t n;

    REQUIRE(fd >= 0 && big);
    memset(big, 'B', CAP + 1000);
    n = write(fd, big, CAP + 1000);
    INFO("write(%zu) = %zd (cap=%zu)", CAP + 1000, n, CAP);
    CHECK(n == (ssize_t)CAP);
    errno = 0;
    CHECK(write(fd, big, 1) == -1 && errno == EAGAIN);
    CHECK(read(fd, tmp, 10) == 10);
    n = write(fd, big, 100);
    INFO("con 10 byte trong, write(100) = %zd", n);
    CHECK(n == 10);
    free(big);
    close(fd);
}

int main(void)
{
    init_test("T03", "write con cho: luu toi da, tra so byte da luu");
    body();
    return finish_test();
}
