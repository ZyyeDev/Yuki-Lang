#include <stdio.h>

int net_bind(int s, const char* addr, int port) {
    (void)s; (void)addr; (void)port;
    return 0;
}

int net_listen(int s, int backlog) {
    (void)s; (void)backlog;
    return 0;
}

int net_accept(int s) {
    (void)s;
    return -1;
}
