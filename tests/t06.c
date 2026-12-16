#include "common.h"

static void body(void)
{
    int r = open(DEV0, O_RDONLY), w = open(DEV0, O_WRONLY);
    char blk[64], tmp[128];
    struct targ a = { 0 };
    pthread_t t;

    REQUIRE(r >= 0 && w >= 0);
    fill(w);
    memset(blk, 'W', sizeof blk);
    a.fd = w;
    a.buf = blk;
    a.len = 64;
    pthread_create(&t, NULL, wr_thread, &a);
    msleep(200);
    CHECK(atomic_load(&a.done) == 0);
    CHECK(read(r, tmp, 128) == 128);
    pthread_join(t, NULL);
    INFO("writer dang ngu duoc danh thuc sau khi reader giai phong cho: ret=%zd", a.ret);
    CHECK(a.ret == 64);
    close(r);
    close(w);
}

int main(void)
{
    init_test("T06", "write ngu khi buffer day");
    body();
    return finish_test();
}
