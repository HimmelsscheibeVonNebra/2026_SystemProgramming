/* thfork.c — 다른 스레드가 잠금을 쥔 채로 fork하면
 * 사용법: ./thfork plain | atfork                               */
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static int nthreads(void)           /* /proc/self/task의 항목 수 */
{
    DIR *d = opendir("/proc/self/task");
    struct dirent *e;
    int n = 0;
    while ((e = readdir(d)) != NULL)
        if (e->d_name[0] != '.')
            n++;
    closedir(d);
    return n;
}

static void *holder(void *arg)      /* 잠금을 1초 동안 쥐고 있는다 */
{
    (void)arg;
    pthread_mutex_lock(&lock);
    printf("[holder] 잠금을 쥐고 1초 일한다\n");
    sleep(1);
    pthread_mutex_unlock(&lock);
    printf("[holder] 잠금을 풀었다\n");
    return NULL;
}

static void prepare(void) { pthread_mutex_lock(&lock); }   /* fork 직전 */
static void release(void) { pthread_mutex_unlock(&lock); } /* fork 직후 */

int main(int argc, char *argv[])
{
    const char *m = argc > 1 ? argv[1] : "plain";
    if (strcmp(m, "plain") != 0 && strcmp(m, "atfork") != 0) {
        fprintf(stderr, "사용법: %s plain | atfork\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IONBF, 0);   /* fork 전에 버퍼가 비어 있게 */
    if (strcmp(m, "atfork") == 0)       /* 직전에 잠그고, 직후에 푼다 */
        pthread_atfork(prepare, release, release);
    pthread_t h;
    pthread_create(&h, NULL, holder, NULL);
    usleep(100000);                     /* holder가 먼저 잠그게 */
    printf("부모: 스레드 %d개인 채로 fork한다\n", nthreads());
    pid_t pid = fork();
    if (pid == 0) {
        printf("  자식: 스레드 %d개\n", nthreads());
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 3;                 /* 3초까지만 기다린다 */
        int err = pthread_mutex_timedlock(&lock, &ts);
        printf("  자식: 잠금 %s\n", err == 0 ? "얻음" : err == ETIMEDOUT
               ? "못 얻음 — 3초 동안 아무도 풀지 않았다" : strerror(err));
        _exit(err == 0 ? 0 : 1);
    }
    pthread_join(h, NULL);
    int st;
    waitpid(pid, &st, 0);
    printf("부모: 자식의 종료 코드 %d\n", WEXITSTATUS(st));
    return 0;
}
