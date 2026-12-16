#include "common.h"

static void body(void)
{
    int r = open(DEV0, O_RDONLY), w = open(DEV0, O_WRONLY);
    char b[8];
    struct targ a = { 0 };
    pthread_t t;

    REQUIRE(r >= 0 && w >= 0);
    a.fd = r;
    a.buf = b;
    a.len = 8;
    pthread_create(&t, NULL, rd_thread, &a);
    msleep(200);
    CHECK(atomic_load(&a.done) == 0);
    CHECK(write(w, "12345678", 8) == 8);
    pthread_join(t, NULL);
    CHECK(a.ret == 8 && !memcmp(b, "12345678", 8));
    close(r);
    close(w);
}

int main(void)
{
    init_test("T04", "read ngu khi buffer rong, con writer");
    body();
    return finish_test();
}
