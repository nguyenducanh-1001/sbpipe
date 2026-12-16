#include "common.h"

static void on_usr1(int s)
{
    (void)s;
}

static void body(void)
{
    struct sigaction sa;
    int r, w;
    char b[8], blk[64] = { 0 };
    struct targ a = { 0 };
    pthread_t t;

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_usr1;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    REQUIRE(sigaction(SIGUSR1, &sa, NULL) == 0);

    r = open(DEV0, O_RDONLY);
    w = open(DEV0, O_WRONLY);
    REQUIRE(r >= 0 && w >= 0);

    a.fd = r;
    a.buf = b;
    a.len = 8;
    pthread_create(&t, NULL, rd_thread, &a);
    msleep(200);
    pthread_kill(t, SIGUSR1);
    pthread_join(t, NULL);
    INFO("read bi signal: ret=%zd errno=%d (EINTR=%d)", a.ret, a.err, EINTR);
    CHECK(a.ret == -1 && a.err == EINTR);

    fill(w);
    memset(&a, 0, sizeof a);
    a.fd = w;
    a.buf = blk;
    a.len = 64;
    pthread_create(&t, NULL, wr_thread, &a);
    msleep(200);
    pthread_kill(t, SIGUSR1);
    pthread_join(t, NULL);
    INFO("write bi signal: ret=%zd errno=%d (EINTR=%d)", a.ret, a.err, EINTR);
    CHECK(a.ret == -1 && a.err == EINTR);

    close(r);
    close(w);
}

int main(void)
{
    init_test("T09", "signal khi dang ngu -> EINTR (-ERESTARTSYS)");
    body();
    return finish_test();
}
