#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <stdatomic.h>
#include <sys/mman.h>

#define DEV0 "/dev/sbpipe0"
#define DEV1 "/dev/sbpipe1"

static size_t CAP = 4096;
static int fails;
static const char *cur_id = "";

#define CHECK(c) do { if (!(c)) { printf("    FAILED: %s (line %d)\n", #c, __LINE__); fails++; } } while (0)
#define REQUIRE(c) do { if (!(c)) { printf("    FAILED: %s (line %d)\n", #c, __LINE__); fails++; return; } } while (0)
#define INFO(...) do { printf("    "); printf(__VA_ARGS__); printf("\n"); } while (0)

static inline void on_alarm(int s)
{
    (void)s;
    dprintf(2, "TIMEOUT in %s (test treo)\n", cur_id);
    _exit(2);
}

static inline void msleep(int ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static inline void drain(const char *path)
{
    char b[4096];
    int fd = open(path, O_RDWR | O_NONBLOCK);

    if (fd < 0)
        return;
    while (read(fd, b, sizeof b) > 0)
        ;
    close(fd);
}

static inline void fill(int fd)
{
    char b[4096];
    size_t left = CAP;

    memset(b, 'F', sizeof b);
    while (left) {
        ssize_t n = write(fd, b, left < sizeof b ? left : sizeof b);
        if (n <= 0)
            break;
        left -= n;
    }
}

struct targ {
    int fd;
    void *buf;
    size_t len;
    ssize_t ret;
    int err;
    atomic_int done;
};

static inline void *rd_thread(void *p)
{
    struct targ *a = p;

    a->ret = read(a->fd, a->buf, a->len);
    a->err = errno;
    atomic_store(&a->done, 1);
    return NULL;
}

static inline void *wr_thread(void *p)
{
    struct targ *a = p;

    a->ret = write(a->fd, a->buf, a->len);
    a->err = errno;
    atomic_store(&a->done, 1);
    return NULL;
}

static inline void *delayed_write(void *p)
{
    struct targ *a = p;

    msleep(100);
    a->ret = write(a->fd, "x", 1);
    return NULL;
}

static inline void init_test(const char *id, const char *desc)
{
    FILE *f = fopen("/sys/module/sbpipe/parameters/capacity", "r");

    if (f) {
        unsigned long c;
        if (fscanf(f, "%lu", &c) == 1)
            CAP = c;
        fclose(f);
    }
    cur_id = id;
    signal(SIGALRM, on_alarm);
    setvbuf(stdout, NULL, _IOLBF, 0);
    drain(DEV0);
    drain(DEV1);
    fails = 0;
    printf("[%s] %s (capacity=%zu, cpus=%ld)\n", id, desc, CAP,
           sysconf(_SC_NPROCESSORS_ONLN));
    alarm(30);
}

static inline int finish_test(void)
{
    alarm(0);
    drain(DEV0);
    drain(DEV1);
    printf("[%s] %s\n", cur_id, fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
