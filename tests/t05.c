#include "common.h"

static void body(void)
{
    int r = open(DEV0, O_RDONLY), w = open(DEV0, O_WRONLY);
    char b[16];
    struct targ a = { 0 };
    pthread_t t;

    REQUIRE(r >= 0 && w >= 0);
    CHECK(write(w, "xy", 2) == 2);
    close(w);
    CHECK(read(r, b, 16) == 2 && !memcmp(b, "xy", 2));
    CHECK(read(r, b, 16) == 0);
    close(r);

    r = open(DEV0, O_RDONLY);
    w = open(DEV0, O_WRONLY);
    REQUIRE(r >= 0 && w >= 0);
    a.fd = r;
    a.buf = b;
    a.len = 16;
    pthread_create(&t, NULL, rd_thread, &a);
    msleep(200);
    CHECK(atomic_load(&a.done) == 0);
    close(w);
    pthread_join(t, NULL);
    INFO("reader dang ngu duoc danh thuc khi writer cuoi dong: ret=%zd", a.ret);
    CHECK(a.ret == 0);
    close(r);
}

int main(void)
{
    init_test("T05", "read tra 0 khi het writer");
    body();
    return finish_test();
}
