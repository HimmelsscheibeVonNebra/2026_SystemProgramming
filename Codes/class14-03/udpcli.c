/* udpcli.c — UDP 클라이언트: 표준 입력의 줄마다 데이터그램 하나를 보낸다
 * 사용: ./udpcli [HOST [PORT]]   (기본 localhost 9300)
 * 답은 1초까지만 기다린다. UDP는 잃어버려도 알려 주지 않기 때문이다. */
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    const char *host = argc > 1 ? argv[1] : "localhost";
    const char *port = argc > 2 ? argv[2] : "9300";
    struct addrinfo hints = { .ai_family = AF_INET,
                              .ai_socktype = SOCK_DGRAM }, *res;
    int e = getaddrinfo(host, port, &hints, &res);
    if (e != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(e));
        return 1;
    }
    int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    /* UDP의 connect: 패킷은 하나도 나가지 않는다. 상대 주소를 기억해 둘 뿐 */
    if (fd < 0 || connect(fd, res->ai_addr, res->ai_addrlen) < 0) {
        perror("connect");
        return 1;
    }
    freeaddrinfo(res);

    struct timeval tv = { .tv_sec = 1 };           /* recv는 1초까지만 */
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    char line[1024], buf[2048];
    int lost = 0;
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = '\0';
        if (send(fd, line, strlen(line), 0) < 0) { /* 한 줄 = 데이터그램 하나 */
            perror("send");
            lost++;
            continue;
        }
        ssize_t r = recv(fd, buf, sizeof buf - 1, 0);
        if (r >= 0) {
            buf[r] = '\0';
            printf("%s\n", buf);
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            printf("(1초 동안 답 없음: \"%s\")\n", line);
            lost++;
        } else {
            printf("recv: %s (\"%s\")\n", strerror(errno), line);
            lost++;
        }
        fflush(stdout);
    }
    close(fd);
    return lost ? 1 : 0;
}
