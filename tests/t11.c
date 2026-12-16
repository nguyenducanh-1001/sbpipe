#include "common.h"

static void body(void)
{
    int fd = open(DEV0, O_RDWR | O_NONBLOCK);
    int w2 = open(DEV0, O_WRONLY);
    struct pollfd p;
    struct targ a = { 0 };
    pthread_t t;
    char b[8];

    REQUIRE(fd >= 0 && w2 >= 0);
    p.fd = fd;
    p.events = POLLIN | POLLOUT;

    p.revents = 0;
    CHECK(poll(&p, 1, 0) == 1);
    CHECK(!(p.revents & POLLIN));
    CHECK(p.revents & POLLOUT);

    CHECK(write(fd, "a", 1) == 1);
    p.revents = 0;
    CHECK(poll(&p, 1, 0) == 1);
    CHECK(p.revents & POLLIN);
    CHECK(p.revents & POLLOUT);

    fill(fd);
    p.revents = 0;
    CHECK(poll(&p, 1, 0) == 1);
    CHECK(p.revents & POLLIN);
    CHECK(!(p.revents & POLLOUT));

    drain(DEV0);
    p.events = POLLIN;
    p.revents = 0;
    CHECK(poll(&p, 1, 150) == 0);

    a.fd = w2;
    pthread_create(&t, NULL, delayed_write, &a);
    p.revents = 0;
    CHECK(poll(&p, 1, 3000) == 1);
    CHECK(p.revents & POLLIN);
    pthread_join(t, NULL);
    CHECK(read(fd, b, 8) == 1);
    close(fd);
    close(w2);
}

int main(void)
{
    init_test("T11", "poll(): POLLIN/POLLOUT dung + danh thuc poll");
    body();
    return finish_test();
}
