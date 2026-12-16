#include "common.h"

static void body(void)
{
    int fd = open(DEV0, O_RDWR);

    REQUIRE(fd >= 0);
    errno = 0;
    CHECK(lseek(fd, 0, SEEK_SET) == -1 && errno == ESPIPE);
    errno = 0;
    CHECK(lseek(fd, 0, SEEK_CUR) == -1 && errno == ESPIPE);
    errno = 0;
    CHECK(lseek(fd, 0, SEEK_END) == -1 && errno == ESPIPE);
    close(fd);
}

int main(void)
{
    init_test("T01", "lseek() -> ESPIPE");
    body();
    return finish_test();
}
