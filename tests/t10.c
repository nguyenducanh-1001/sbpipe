#include "common.h"

static void body(void)
{
    int fd = open(DEV0, O_RDWR | O_NONBLOCK);
    long ps = sysconf(_SC_PAGESIZE);
    char *m, *edge, ref[30], got[100];
    void *volatile bad = (void *)1;
    int i;

    REQUIRE(fd >= 0);
    m = mmap(NULL, 2 * ps, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    REQUIRE(m != MAP_FAILED);
    REQUIRE(mprotect(m + ps, ps, PROT_NONE) == 0);
    edge = m + ps - 10;
    memset(edge, 'Z', 10);

    for (i = 0; i < 30; i++)
        ref[i] = 'A' + i % 26;
    CHECK(write(fd, ref, 30) == 30);

    errno = 0;
    CHECK(read(fd, bad, 30) == -1 && errno == EFAULT);
    errno = 0;
    CHECK(read(fd, edge, 30) == -1 && errno == EFAULT);
    errno = 0;
    CHECK(write(fd, bad, 10) == -1 && errno == EFAULT);
    errno = 0;
    CHECK(write(fd, edge, 20) == -1 && errno == EFAULT);

    i = (int)read(fd, got, sizeof got);
    INFO("sau cac lenh EFAULT, doc lai duoc %d byte (mong doi 30)", i);
    CHECK(i == 30 && !memcmp(got, ref, 30));
    munmap(m, 2 * ps);
    close(fd);
}

int main(void)
{
    init_test("T10", "con tro user sai -> EFAULT, buffer khong doi");
    body();
    return finish_test();
}
