#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")

static int winsock_initialized = 0;

static void ensure_winsock(void) {
    if (!winsock_initialized) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0)
            winsock_initialized = 1;
    }
}
#endif

char* yuki_tostring(int value) {
    char* result = (char*)malloc(32);
    if (result)
        snprintf(result, 32, "%d", value);
    return result;
}

#ifdef _WIN32
int fs_mkdir(const char* path) {
    return _mkdir(path);
}
#else
#include <sys/stat.h>
int fs_mkdir(const char* path) {
    return mkdir(path, 0777);
}
#endif

int fs_exists(const char* path) {
    FILE* file = fopen(path, "r");
    if (!file)
        return 0;
    fclose(file);
    return 1;
}

int net_bind(int s, const char* addr, int port) {
#ifdef _WIN32
    ensure_winsock();
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((u_short)port);
    if (addr && strcmp(addr, "") != 0)
        sa.sin_addr.s_addr = inet_addr(addr);
    else
        sa.sin_addr.s_addr = INADDR_ANY;
    return bind(s, (struct sockaddr*)&sa, sizeof(sa));
#else
    (void)s; (void)addr; (void)port;
    return 0;
#endif
}

int net_listen(int s, int backlog) {
#ifdef _WIN32
    ensure_winsock();
    return listen(s, backlog);
#else
    (void)s; (void)backlog;
    return 0;
#endif
}

int net_accept(int s) {
#ifdef _WIN32
    ensure_winsock();
    return accept(s, NULL, NULL);
#else
    (void)s;
    return -1;
#endif
}

int net_connect(int s, const char* addr, int port) {
#ifdef _WIN32
    ensure_winsock();
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((u_short)port);
    sa.sin_addr.s_addr = inet_addr(addr);
    return connect(s, (struct sockaddr*)&sa, sizeof(sa));
#else
    (void)s; (void)addr; (void)port;
    return 0;
#endif
}

int net_socket(int domain, int type, int protocol) {
#ifdef _WIN32
    WSADATA wsa;
    int wsaresult = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (wsaresult != 0)
        return -1;
    SOCKET s = socket(domain, type, protocol);
    if (s == INVALID_SOCKET)
        return -1;
    return (int)s;
#else
    (void)domain; (void)type; (void)protocol;
    return -1;
#endif
}

int net_send(int s, const char* buf, int len, int flags) {
#ifdef _WIN32
    ensure_winsock();
    return (int)send(s, buf, len, flags);
#else
    (void)s; (void)buf; (void)len; (void)flags;
    return -1;
#endif
}

int net_recv(int s, char* buf, int len, int flags) {
#ifdef _WIN32
    ensure_winsock();
    return (int)recv(s, buf, len, flags);
#else
    (void)s; (void)buf; (void)len; (void)flags;
    return -1;
#endif
}

int net_close(int s) {
#ifdef _WIN32
    ensure_winsock();
    int r = closesocket(s);
    if (winsock_initialized) {
        WSACleanup();
        winsock_initialized = 0;
    }
    return r;
#else
    (void)s;
    return 0;
#endif
}

char* net_http_get(const char* url) {
    (void)url;
    return NULL;
}

char* net_http_post(const char* url, const char* data) {
    (void)url; (void)data;
    return NULL;
}
