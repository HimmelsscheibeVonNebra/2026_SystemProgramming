/* thweb.c — 스레드 풀 웹 서버: 메인은 accept만, 일꾼 N개가 요청을 처리한다
 * 사용법: ./thweb 포트 일꾼수 [문서 폴더(기본 www)]
 * GET만 받는다(HTTP/1.0). /slow는 1초 걸리는 요청 — 병렬 처리 확인용 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "jobq.h"

static struct jobq jq = JOBQ_INIT;   /* 일감 = 연결된 소켓의 fd */
static const char *root = "www";
static int lfd;                      /* 듣는 소켓 */
static atomic_int stopping;          /* 시그널 스레드가 1로 바꾼다 */

static void write_all(int fd, const char *p, size_t n)
{
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w <= 0) return;          /* 상대가 끊었으면 그만 */
        p += w;
        n -= (size_t)w;
    }
}

static void head(int fd, int code, const char *msg, const char *type,
                 long len)           /* 상태 줄과 헤더 */
{
    char h[256];
    int n = snprintf(h, sizeof h, "HTTP/1.0 %d %s\r\nContent-Type: %s\r\n"
                     "Content-Length: %ld\r\nConnection: close\r\n\r\n",
                     code, msg, type, len);
    write_all(fd, h, (size_t)n);
}

static void text(int fd, int code, const char *msg, const char *body)
{
    head(fd, code, msg, "text/plain; charset=utf-8", (long)strlen(body));
    write_all(fd, body, strlen(body));
}

static const char *type_of(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (dot && strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
    if (dot && strcmp(dot, ".txt") == 0) return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

static void serve_file(int fd, const char *path)   /* 문서 폴더의 파일 */
{
    char file[512];
    snprintf(file, sizeof file, "%s%s%s", root, path,
             path[strlen(path) - 1] == '/' ? "index.html" : "");
    int in = open(file, O_RDONLY);
    struct stat st;
    if (in < 0 || fstat(in, &st) < 0 || !S_ISREG(st.st_mode)) {
        if (in >= 0) close(in);
        text(fd, 404, "Not Found", "404 없는 문서\n");
        return;
    }
    head(fd, 200, "OK", type_of(file), (long)st.st_size);
    char buf[4096];
    ssize_t n;
    while ((n = read(in, buf, sizeof buf)) > 0)
        write_all(fd, buf, (size_t)n);
    close(in);
}

static void handle(int fd, long no)  /* 요청 하나를 처리한다 */
{
    char req[2048], method[8], path[256];
    size_t len = 0;
    ssize_t n;                       /* 빈 줄(헤더의 끝)까지 읽는다 */
    while (len < sizeof req - 1 &&
           (n = read(fd, req + len, sizeof req - 1 - len)) > 0) {
        len += (size_t)n;
        req[len] = '\0';
        if (strstr(req, "\r\n\r\n") || strstr(req, "\n\n")) break;
    }
    req[len] = '\0';
    if (sscanf(req, "%7s %255s", method, path) != 2 || path[0] != '/') {
        text(fd, 400, "Bad Request", "400 요청 줄을 읽지 못했다\n");
        return;
    }
    printf("[w%ld tid %d] %s %s\n", no, gettid(), method, path);
    if (strcmp(method, "GET") != 0)
        text(fd, 405, "Method Not Allowed", "405 GET만 받는다\n");
    else if (strstr(path, ".."))     /* 문서 폴더 밖으로 나가지 못하게 */
        text(fd, 403, "Forbidden", "403 경로에 ..은 안 된다\n");
    else if (strcmp(path, "/slow") == 0) {
        sleep(1);                    /* 오래 걸리는 일(DB · 계산)이라 하자 */
        char body[64];
        snprintf(body, sizeof body, "w%ld: 1초 걸려 처리했다\n", no);
        text(fd, 200, "OK", body);
    } else
        serve_file(fd, path);
}

static void *worker(void *arg)       /* fd를 꺼내 처리하고 닫는다 */
{
    long no = (long)arg, served = 0;
    int fd;
    while ((fd = jq_get(&jq)) >= 0) {
        handle(fd, no);
        close(fd);
        served++;
    }
    return (void *)served;
}

static void *sig_main(void *arg)     /* Ctrl-C → accept를 깨운다 */
{
    int sig;
    sigwait(arg, &sig);
    atomic_store(&stopping, 1);
    printf("[시그널 스레드] %s → 새 연결 그만\n", strsignal(sig));
    shutdown(lfd, SHUT_RD);          /* 막혀 있는 accept가 돌아온다 */
    return NULL;
}

static int listen_on(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port),
                            .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(fd, 64) < 0) {
        perror("bind/listen");
        exit(1);
    }
    return fd;
}

int main(int argc, char *argv[])
{
    int nw = argc > 2 ? atoi(argv[2]) : 0;
    if (nw < 1 || nw > 64) {
        fprintf(stderr, "사용법: %s 포트 일꾼수(1-64) [문서 폴더]\n", argv[0]);
        return 2;
    }
    if (argc > 3) root = argv[3];
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN);        /* 끊긴 상대에게 써도 죽지 않게 */
    lfd = listen_on(atoi(argv[1]));
    sigset_t set;                    /* ① 막고 → ② 담당 → ③ 일꾼 */
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    pthread_t st, w[64];
    pthread_create(&st, NULL, sig_main, &set);
    pthread_detach(st);
    for (long i = 0; i < nw; i++)
        pthread_create(&w[i], NULL, worker, (void *)(i + 1));
    printf("thweb: 포트 %s, 일꾼 %d, 문서 폴더 %s\n", argv[1], nw, root);
    for (;;) {                       /* ④ 메인은 받아서 큐에 넣기만 */
        int c = accept(lfd, NULL, NULL);
        if (c < 0) {
            if (atomic_load(&stopping)) break;
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }
        jq_put(&jq, c);
    }
    jq_stop(&jq, 0);                 /* ⑤ 받은 요청은 다 처리하고 끝 */
    long total = 0;
    for (int i = 0; i < nw; i++) {
        void *ret;
        pthread_join(w[i], &ret);
        printf("  w%d: %ld개\n", i + 1, (long)ret);
        total += (long)ret;
    }
    printf("thweb: 처리한 요청 %ld개, 끝\n", total);
    close(lfd);
    return 0;
}
