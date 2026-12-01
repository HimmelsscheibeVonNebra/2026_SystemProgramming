/* hdrdump.c — tcpdump -w로 저장한 pcap 파일을 읽어 계층마다 머리를 풀어 찍는다
 * 사용: ./hdrdump FILE.pcap   (이더넷 인터페이스에서 잡은 파일: -i eth0)
 * pcap 파일 머리는 기록한 기계의 순서, 패킷 머리는 네트워크 순서다. */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* 네트워크 순서(큰 쪽 먼저)로 2 · 4바이트를 읽는다 — 어느 기계에서나 같다 */
static uint16_t get16(const uint8_t *p) { return p[0] << 8 | p[1]; }
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)get16(p) << 16 | get16(p + 2);
}

/* pcap 파일 머리: 기록한 기계의 순서. 다르면 뒤집는다 */
static uint32_t rd32(const uint8_t *p, int swap)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return swap ? __builtin_bswap32(v) : v;
}

static char *mac(const uint8_t *p, char *s)
{
    sprintf(s, "%02x:%02x:%02x:%02x:%02x:%02x",
            p[0], p[1], p[2], p[3], p[4], p[5]);
    return s;
}

static char *ip4(const uint8_t *p, char *s)
{
    sprintf(s, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
    return s;
}

/* L7: 머리를 다 벗기고 남은 것 — 앞 32바이트만 글자로 */
static void payload(const uint8_t *p, int n)
{
    printf("  L7 데이터    %d바이트", n);
    if (n > 0) {
        printf("  \"");
        for (int i = 0; i < n && i < 32; i++) {
            if (p[i] == '\n') printf("\\n");
            else putchar(isprint(p[i]) ? p[i] : '.');
        }
        printf(n > 32 ? "\"…" : "\"");
    }
    putchar('\n');
}

static void tcp(const uint8_t *p, int n)
{
    if (n < 20) return;
    int off = (p[12] >> 4) * 4;                    /* TCP 머리 길이(옵션 포함) */
    uint8_t f = p[13];                             /* 깃발: tcpdump와 같은 글자 */
    char fl[8];
    int k = 0;
    if (f & 0x02) fl[k++] = 'S';                   /* SYN */
    if (f & 0x01) fl[k++] = 'F';                   /* FIN */
    if (f & 0x08) fl[k++] = 'P';                   /* PSH */
    if (f & 0x04) fl[k++] = 'R';                   /* RST */
    if (f & 0x10) fl[k++] = '.';                   /* ACK */
    fl[k] = '\0';
    printf("  L4 TCP       %u → %u  [%s]  seq %u  ack %u  win %u\n",
           get16(p), get16(p + 2), fl, get32(p + 4), get32(p + 8),
           get16(p + 14));
    payload(p + off, n - off);
}

static void udp(const uint8_t *p, int n)
{
    if (n < 8) return;
    printf("  L4 UDP       %u → %u  길이 %u\n",
           get16(p), get16(p + 2), get16(p + 4));
    payload(p + 8, n - 8);
}

static void icmp(const uint8_t *p, int n)
{
    if (n < 8) return;
    const char *what = p[0] == 8 ? "echo 요청" : p[0] == 0 ? "echo 응답"
                     : p[0] == 3 ? "목적지 도달 불가" : p[0] == 11 ? "TTL 초과" : "";
    printf("  L4 ICMP      type %u code %u  %s\n", p[0], p[1], what);
}

static void ipv4(const uint8_t *p, int n)
{
    if (n < 20) return;
    int ihl = (p[0] & 0x0f) * 4;                   /* IP 머리 길이 */
    int total = get16(p + 2);                      /* IP 패킷 전체 길이 */
    if (total > n) total = n;                      /* 덧붙임(패딩)은 버린다 */
    char a[16], b[16];
    const char *name = p[9] == 6 ? "TCP" : p[9] == 17 ? "UDP"
                     : p[9] == 1 ? "ICMP" : "?";
    printf("  L3 IPv4      %s → %s  ttl %u  proto %u(%s)  길이 %u\n",
           ip4(p + 12, a), ip4(p + 16, b), p[8], p[9], name, get16(p + 2));
    if (p[9] == 6) tcp(p + ihl, total - ihl);
    else if (p[9] == 17) udp(p + ihl, total - ihl);
    else if (p[9] == 1) icmp(p + ihl, total - ihl);
}

static void arp(const uint8_t *p, int n)
{
    if (n < 28) return;
    char a[16], b[16], m[18];
    if (get16(p + 6) == 1)                         /* 1 = 요청, 2 = 응답 */
        printf("  L3 ARP       요청: %s 는 누구? %s 에게 알려 줘\n",
               ip4(p + 24, a), ip4(p + 14, b));
    else
        printf("  L3 ARP       응답: %s 는 %s\n", ip4(p + 14, a), mac(p + 8, m));
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "사용: %s FILE.pcap\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    uint8_t gh[24];                                /* pcap 파일 머리 24바이트 */
    if (fread(gh, 1, 24, f) != 24) {
        fprintf(stderr, "hdrdump: pcap 머리가 없다\n");
        return 1;
    }
    uint32_t magic;
    memcpy(&magic, gh, 4);                         /* 이 기계의 순서로 읽어 본다 */
    int swap;
    if (magic == 0xa1b2c3d4 || magic == 0xa1b23c4d) swap = 0;
    else if (magic == 0xd4c3b2a1 || magic == 0x4d3cb2a1) swap = 1;
    else {
        fprintf(stderr, "hdrdump: pcap 파일이 아니다 (magic %08x)\n", magic);
        return 1;
    }
    uint32_t link = rd32(gh + 20, swap);
    if (link != 1) {                               /* 1 = 이더넷 */
        fprintf(stderr, "hdrdump: 이더넷이 아니다 (linktype %u)\n", link);
        return 1;
    }
    printf("pcap 머리: magic %08x (%s) · linktype 1 이더넷\n",
           magic, swap ? "뒤집어 읽음" : "이 기계와 같은 순서");

    uint8_t rh[16], pkt[65536];                    /* 기록마다 머리 16바이트 */
    for (int k = 1; fread(rh, 1, 16, f) == 16; k++) {
        uint32_t len = rd32(rh + 8, swap);         /* 파일에 담긴 길이 */
        if (len > sizeof pkt || fread(pkt, 1, len, f) != len) {
            fprintf(stderr, "hdrdump: 기록 %d이 잘렸다\n", k);
            return 1;
        }
        printf("#%d  %u바이트\n", k, len);
        if (len < 14) continue;
        char s[18], d[18];
        uint16_t type = get16(pkt + 12);           /* 다음 머리의 종류 */
        printf("  L2 이더넷    %s → %s  type 0x%04x\n",
               mac(pkt + 6, s), mac(pkt, d), type);
        if (type == 0x0800) ipv4(pkt + 14, len - 14);
        else if (type == 0x0806) arp(pkt + 14, len - 14);
    }
    fclose(f);
    return 0;
}
