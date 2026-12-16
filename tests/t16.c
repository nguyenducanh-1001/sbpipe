#include "common.h"

#define NW 4
#define NR 4
#define MAXSEQ (1u << 26)
#define MAGIC 0x5B1BE5B1u

struct rec {
    uint32_t magic;
    uint32_t wid;
    uint32_t seq;
    uint32_t crc;
    uint8_t pad[16];
};

_Static_assert(sizeof(struct rec) == 32, "rec phai dung 32 byte");

struct wctx {
    int fd;
    int id;
    long sent;
    atomic_long cnt;
};

struct rctx {
    int fd;
    int id;
    atomic_long cnt;
};

static int duration = 60;
static atomic_int stop_flag;
static _Atomic uint64_t *seen[NW];
static atomic_long dups, corrupt, bad_len, rerr, werr;

static uint32_t checksum(const struct rec *r)
{
    const uint8_t *p = (const uint8_t *)r;
    uint32_t h = 2166136261u;
    size_t i;

    for (i = 0; i < sizeof *r; i++) {
        if (i >= 12 && i < 16)
            continue;
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void make_rec(struct rec *r, uint32_t wid, uint32_t seq)
{
    int i;

    r->magic = MAGIC;
    r->wid = wid;
    r->seq = seq;
    for (i = 0; i < 16; i++)
        r->pad[i] = (uint8_t)(wid * 31 + seq * 7 + i);
    r->crc = checksum(r);
}

static void *writer(void *p)
{
    struct wctx *c = p;
    struct rec r;
    uint32_t seq = 0;
    unsigned rnd = c->id * 7919u + 1;

    while (!atomic_load_explicit(&stop_flag, memory_order_relaxed) &&
           seq < MAXSEQ) {
        ssize_t n;

        make_rec(&r, c->id, seq);
        n = write(c->fd, &r, sizeof r);
        if (n != (ssize_t)sizeof r) {
            if (n < 0 && errno == EINTR)
                continue;
            atomic_fetch_add(&werr, 1);
            break;
        }
        seq++;
        atomic_store_explicit(&c->cnt, seq, memory_order_relaxed);
        if ((c->id & 1) && (seq & 1023) == 0) {
            rnd = rnd * 1103515245u + 12345u;
            usleep((rnd >> 16) % 300);
        }
    }
    c->sent = seq;
    close(c->fd);
    return NULL;
}

static void *reader(void *p)
{
    struct rctx *c = p;
    struct rec r;
    unsigned rnd = c->id * 104729u + 3;
    long local = 0;

    for (;;) {
        ssize_t n = read(c->fd, &r, sizeof r);
        uint64_t bit, old;

        if (n == 0)
            break;
        if (n < 0) {
            if (errno == EINTR)
                continue;
            atomic_fetch_add(&rerr, 1);
            break;
        }
        if (n != (ssize_t)sizeof r) {
            atomic_fetch_add(&bad_len, 1);
            continue;
        }
        if (r.magic != MAGIC || r.wid >= NW || r.seq >= MAXSEQ ||
            r.crc != checksum(&r)) {
            atomic_fetch_add(&corrupt, 1);
            continue;
        }
        bit = 1ull << (r.seq & 63);
        old = atomic_fetch_or(&seen[r.wid][r.seq >> 6], bit);
        if (old & bit)
            atomic_fetch_add(&dups, 1);
        local++;
        atomic_store_explicit(&c->cnt, local, memory_order_relaxed);
        if ((c->id & 1) && (local & 1023) == 0) {
            rnd = rnd * 1103515245u + 12345u;
            usleep((rnd >> 16) % 300);
        }
    }
    return NULL;
}

static void body(void)
{
    pthread_t wt[NW], rt[NR];
    struct wctx wc[NW];
    struct rctx rc[NR];
    long total_sent = 0, total_read = 0, lost_all = 0, phantom = 0;
    long set_all = 0, set_in = 0;
    int i, t;
    size_t k;
    struct timespec t0, t1;
    double secs;

    memset(wc, 0, sizeof wc);
    memset(rc, 0, sizeof rc);
    for (i = 0; i < NW; i++) {
        seen[i] = calloc(MAXSEQ / 64, sizeof(uint64_t));
        REQUIRE(seen[i] != NULL);
    }
    for (i = 0; i < NW; i++) {
        wc[i].id = i;
        wc[i].fd = open(DEV0, O_WRONLY);
        REQUIRE(wc[i].fd >= 0);
    }
    for (i = 0; i < NR; i++) {
        rc[i].id = i;
        rc[i].fd = open(DEV0, O_RDONLY);
        REQUIRE(rc[i].fd >= 0);
    }

    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (i = 0; i < NR; i++)
        pthread_create(&rt[i], NULL, reader, &rc[i]);
    for (i = 0; i < NW; i++)
        pthread_create(&wt[i], NULL, writer, &wc[i]);

    for (t = 1; t <= duration; t++) {
        long w = 0, r = 0;

        sleep(1);
        if (t % 10 == 0 || t == duration) {
            for (i = 0; i < NW; i++)
                w += atomic_load(&wc[i].cnt);
            for (i = 0; i < NR; i++)
                r += atomic_load(&rc[i].cnt);
            INFO("t=%3ds  da ghi=%ld  da doc=%ld", t, w, r);
        }
    }

    atomic_store(&stop_flag, 1);
    for (i = 0; i < NW; i++)
        pthread_join(wt[i], NULL);
    for (i = 0; i < NR; i++)
        pthread_join(rt[i], NULL);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    secs = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;

    for (i = 0; i < NR; i++) {
        total_read += atomic_load(&rc[i].cnt);
        close(rc[i].fd);
    }

    for (i = 0; i < NW; i++) {
        long sent = wc[i].sent, in_range = 0, full = sent >> 6;
        int rem = sent & 63;

        total_sent += sent;
        for (k = 0; k < (size_t)full; k++)
            in_range += __builtin_popcountll(seen[i][k]);
        if (rem)
            in_range += __builtin_popcountll(seen[i][full] &
                                             ((1ull << rem) - 1));
        for (k = 0; k < MAXSEQ / 64; k++)
            set_all += __builtin_popcountll(seen[i][k]);
        set_in += in_range;
        lost_all += sent - in_range;
        INFO("writer %d: ghi=%ld  doc-duoc=%ld  mat=%ld", i, sent, in_range,
             sent - in_range);
    }
    phantom = set_all - set_in;

    INFO("tong ghi=%ld  tong doc=%ld  (%.0f ban ghi/s, %.1f MB/s, %.1fs)",
         total_sent, total_read, total_read / secs,
         total_read * 32.0 / secs / 1048576.0, secs);
    INFO("mat=%ld  doc-hai-lan=%ld  tron/hong=%ld  sai-do-dai=%ld  "
         "phantom=%ld  loi-read=%ld  loi-write=%ld",
         lost_all, (long)atomic_load(&dups), (long)atomic_load(&corrupt),
         (long)atomic_load(&bad_len), phantom, (long)atomic_load(&rerr),
         (long)atomic_load(&werr));

    CHECK(total_sent > 0);
    CHECK(lost_all == 0);
    CHECK(atomic_load(&dups) == 0);
    CHECK(atomic_load(&corrupt) == 0);
    CHECK(atomic_load(&bad_len) == 0);
    CHECK(phantom == 0);
    CHECK(atomic_load(&rerr) == 0);
    CHECK(atomic_load(&werr) == 0);
    CHECK(total_read == total_sent);

    for (i = 0; i < NW; i++)
        free(seen[i]);
}

int main(int argc, char **argv)
{
    if (argc > 1 && atoi(argv[1]) > 0)
        duration = atoi(argv[1]);
    init_test("T16", "stress 4 writer + 4 reader, ban ghi 32B tu kiem chung");
    alarm(duration + 120);
    INFO("thoi gian chay: %d giay", duration);
    body();
    return finish_test();
}
