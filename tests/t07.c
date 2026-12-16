#include "common.h"

#define NW 4
#define NR 2
#define NBLK 20000

static atomic_long wr_err;

struct wctx {
    int fd;
    int id;
};

struct rctx {
    int fd;
    long cnt[NW];
    long mixed;
    long bad;
};

static void *w7(void *p)
{
    struct wctx *c = p;
    unsigned char b[64];
    int i;

    memset(b, c->id + 1, sizeof b);
    for (i = 0; i < NBLK; i++) {
        if (write(c->fd, b, 64) != 64) {
            atomic_fetch_add(&wr_err, 1);
            break;
        }
    }
    close(c->fd);
    return NULL;
}

static void *r7(void *p)
{
    struct rctx *c = p;
    unsigned char b[64];
    int i;

    for (;;) {
        ssize_t n = read(c->fd, b, 64);
        int v, mix;

        if (n == 0)
            break;
        if (n < 0) {
            c->bad++;
            break;
        }
        if (n != 64) {
            c->bad++;
            continue;
        }
        v = b[0];
        mix = (v < 1 || v > NW);
        for (i = 1; i < 64; i++)
            if (b[i] != b[0])
                mix = 1;
        if (mix)
            c->mixed++;
        else
            c->cnt[v - 1]++;
    }
    return NULL;
}

static void body(void)
{
    pthread_t wt[NW], rt[NR];
    struct wctx wc[NW];
    struct rctx rc[NR];
    long sum[NW] = { 0 }, mixed = 0, bad = 0;
    int i, j;

    memset(rc, 0, sizeof rc);
    atomic_store(&wr_err, 0);
    for (i = 0; i < NW; i++) {
        wc[i].id = i;
        wc[i].fd = open(DEV0, O_WRONLY);
        REQUIRE(wc[i].fd >= 0);
    }
    for (i = 0; i < NR; i++) {
        rc[i].fd = open(DEV0, O_RDONLY);
        REQUIRE(rc[i].fd >= 0);
    }
    for (i = 0; i < NR; i++)
        pthread_create(&rt[i], NULL, r7, &rc[i]);
    for (i = 0; i < NW; i++)
        pthread_create(&wt[i], NULL, w7, &wc[i]);
    for (i = 0; i < NW; i++)
        pthread_join(wt[i], NULL);
    for (i = 0; i < NR; i++)
        pthread_join(rt[i], NULL);

    for (i = 0; i < NR; i++) {
        mixed += rc[i].mixed;
        bad += rc[i].bad;
        for (j = 0; j < NW; j++)
            sum[j] += rc[i].cnt[j];
        close(rc[i].fd);
    }
    INFO("%d writer x %d khoi 64B, %d reader: mixed=%ld bad=%ld write_err=%ld",
         NW, NBLK, NR, mixed, bad, (long)atomic_load(&wr_err));
    CHECK(mixed == 0);
    CHECK(bad == 0);
    CHECK(atomic_load(&wr_err) == 0);
    for (j = 0; j < NW; j++) {
        INFO("writer %d: doc duoc %ld/%d khoi", j, sum[j], NBLK);
        CHECK(sum[j] == NBLK);
    }
}

int main(void)
{
    init_test("T07", "write <=64B nguyen tu (4W + 2R, du lieu tu kiem chung)");
    body();
    return finish_test();
}
