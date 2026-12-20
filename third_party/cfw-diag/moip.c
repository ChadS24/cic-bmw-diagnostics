/* MOIP diagnosis transport. Protocol derived from MOIP-IOC-USB 1.6, which got
 * JBE replies in the car (CICD16.TXT, 2026-12-20). See include/cicfw/diag.h. */
#include "cicfw/diag.h"
#include <string.h>
#include <errno.h>

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
typedef SOCKET Sock;
#define CLOSESOCK closesocket
#define BADSOCK INVALID_SOCKET
cicfw_u32 cicfw_clock_ms(void) { return (cicfw_u32)GetTickCount(); }
static int set_nonblock(Sock s) { u_long one = 1; return ioctlsocket(s, FIONBIO, &one); }
static int in_progress(void) { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
static int retry(void) { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINTR; }
#else
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int Sock;
#define CLOSESOCK close
#define BADSOCK (-1)
cicfw_u32 cicfw_clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (cicfw_u32)t.tv_sec * 1000u + (cicfw_u32)(t.tv_nsec / 1000000L);
}
static int set_nonblock(Sock s) { int f = fcntl(s, F_GETFL, 0); return f < 0 ? -1 : fcntl(s, F_SETFL, f | O_NONBLOCK); }
static int in_progress(void) { return errno == EINPROGRESS || errno == EAGAIN; }
static int retry(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
#endif

typedef unsigned char Byte;

static long left_ms(cicfw_u32 deadline)
{
    return (long)(int)(deadline - cicfw_clock_ms());
}

/* ---- allowlist ---------------------------------------------------------- */

int cicfw_diag_allowed(const unsigned char *r, unsigned n)
{
    if (!r || !n || n > 128u) return 0;
    switch (r[0]) {
    case 0x1a: return n == 2;                 /* KWP readEcuIdentification */
    case 0x21: return n == 2;                 /* KWP readDataByLocalId */
    case 0x22: return n >= 3 && (n & 1u);     /* one or more 2-byte DIDs */
    case 0x17: return n >= 1 && n <= 3;       /* KWP readStatusOfDTC */
    case 0x18: return n >= 2 && n <= 4;       /* KWP readDTCByStatus */
    case 0x19:                                /* UDS readDTCInformation */
        return n >= 2 && (r[1] == 0x01 || r[1] == 0x02 || r[1] == 0x04 ||
                          r[1] == 0x06 || r[1] == 0x0a);
    case 0x3e: return n == 2 && (r[1] == 0x00 || r[1] == 0x80 || r[1] == 0x01 || r[1] == 0x02);
    case 0x2c:
        /* KWP DDE live values: 2C 10 <id16>... -> 6C 10 <data> (read only). */
        if (n >= 4 && r[1] == 0x10) return (n - 2u) % 2u == 0 && n <= 2u + 2u * 16u;
        /* UDS dynamic DID, ECU RAM only. */
        if (n < 4 || (r[2] != 0xf2 && r[2] != 0xf3)) return 0;
        if (r[1] == 0x03) return n == 4;      /* clear */
        if (r[1] == 0x01) return n >= 8 && (n - 4u) % 4u == 0; /* define by DID */
        return 0;
    default: return 0;
    }
}

int cicfw_diag_clear_allowed(const unsigned char *r, unsigned n)
{
    if (!r || r[0] != 0x14) return 0;
    if (n == 3) return r[1] == 0xff && (r[2] == 0x00 || r[2] == 0xff);
    if (n == 4) return r[1] == 0xff && r[2] == 0xff && r[3] == 0xff;
    return 0;
}

static int request_ok(const unsigned char *r, unsigned n)
{
    return cicfw_diag_allowed(r, n) || cicfw_diag_clear_allowed(r, n);
}

/* ---- framing ------------------------------------------------------------ */

/* Request: len16 type 02 sub DB 0000 FB 06 inst <tester> FktID 0050 OpType 00 00,
 * then payload tester target service... */
int cicfw_moip_build_request(unsigned char *o, unsigned cap, unsigned tester, unsigned target,
                             const unsigned char *req, unsigned n)
{
    unsigned k = 14u + n;
    if (!o || !req || !n || target > 0xffu || tester > 0xffu || target == tester || k > cap || k > 0xffffu)
        return -1;
    o[0] = (Byte)(k >> 8); o[1] = (Byte)k; o[2] = 2; o[3] = 0xdb; o[4] = 0; o[5] = 0;
    o[6] = 6; o[7] = (Byte)tester; o[8] = 0; o[9] = 0x50; o[10] = 0; o[11] = 0;
    o[12] = (Byte)tester; o[13] = (Byte)target;
    memcpy(o + 14, req, n);
    return (int)k;
}

int cicfw_moip_parse(const unsigned char *b, unsigned len, unsigned tester, CicFwMoipEvent *ev)
{
    unsigned i;
    memset(ev, 0, sizeof *ev);
    if (len < 4u || (unsigned)(b[0] << 8 | b[1]) != len) return -1;
    if (b[2] == 6) {
        if (len != 8u) return -1;
        ev->type = CICFW_MOIP_EV_VERSION;
        ev->a = b[4] << 8 | b[5]; ev->b = b[6] << 8 | b[7];
        return 0;
    }
    if (b[2] == 3 && len == 4u) {
        ev->type = CICFW_MOIP_EV_STATUS;
        ev->a = (b[3] == 4) ? 1 : (b[3] == 5 || b[3] == 2) ? 0 : -1;
        return 0;
    }
    if (b[2] != 2 || b[3] != 0xdb || len < 12u) return 0;
    /* Registry: FB 02 / FktID 0A00|0A01 / op 0C. */
    if (!b[4] && !b[5] && b[6] == 2 && b[8] == 10 && b[9] <= 1 && b[10] == 12 && !b[11]) {
        int change = b[9] ? 4 : (len > 12u ? b[12] : -1);
        i = b[9] ? 12u : 13u;
        if (change < 0 || (!b[9] && change > 3) || (len - i) % 4u) return -1;
        if (change < 2 && i != len) return -1;
        ev->type = CICFW_MOIP_EV_REGISTRY; ev->a = change; ev->b = 0;
        for (; i < len; i += 4u)
            if (b[i + 2] == 6 && b[i + 3] == tester) ev->b = change >= 3;
        return 0;
    }
    /* Diagnosis channel 06/<tester> FktID 0050. */
    if (b[6] == 6 && b[7] == tester && !b[8] && b[9] == 0x50) {
        switch (b[10]) {
        case 0x0c: case 0x0d:
            if (len < 15u || len - 14u > CICFW_DIAG_MAX) return -1;
            ev->type = CICFW_MOIP_EV_DIAG;
            ev->frame.source = b[12]; ev->frame.target = b[13];
            ev->frame.size = len - 14u;
            memcpy(ev->frame.bytes, b + 14, len - 14u);
            return 0;
        case 0x0a: case 0x0b:
            ev->type = CICFW_MOIP_EV_PROCESSING; return 0;
        case 0x0f:
            ev->type = CICFW_MOIP_EV_ERROR;
            ev->a = len > 12u ? b[12] : 0; ev->b = len > 13u ? b[13] : 0; return 0;
        case 0x09:
            ev->type = CICFW_MOIP_EV_ERROR;
            ev->a = len > 14u ? b[14] : 0; ev->b = len > 15u ? b[15] : 0; return 0;
        default: return 0;
        }
    }
    return 0;
}

/* ---- socket ------------------------------------------------------------- */

static int wait_sock(Sock s, int wr, cicfw_u32 deadline)
{
    for (;;) {
        fd_set f; struct timeval t; int r; long left = left_ms(deadline);
        if (left <= 0) return 0;
        FD_ZERO(&f); FD_SET(s, &f);
        t.tv_sec = left / 1000; t.tv_usec = (left % 1000) * 1000;
        r = select((int)s + 1, wr ? NULL : &f, wr ? &f : NULL, NULL, &t);
        if (r >= 0) return r > 0;
        if (!retry()) return -1;
    }
}

static int xfer(Sock s, Byte *b, unsigned n, int wr, cicfw_u32 deadline)
{
    while (n) {
        int r = wait_sock(s, wr, deadline);
        if (r <= 0) return r;
        r = wr ? send(s, (char *)b, (int)n, 0) : recv(s, (char *)b, (int)n, 0);
        if (r == 0) return -1;
        if (r < 0) { if (retry()) continue; return -1; }
        b += r; n -= (unsigned)r;
    }
    return 1;
}

/* 1 event, 0 timeout, -1 I/O or malformed. */
static int next_event(CicFwMoip *m, CicFwMoipEvent *ev, cicfw_u32 deadline)
{
    Sock s = (Sock)m->sock;
    unsigned len;
    int r = xfer(s, m->rx, 4, 0, deadline);
    if (r <= 0) return r;
    len = (unsigned)m->rx[0] << 8 | m->rx[1];
    if (len < 4u || len > sizeof m->rx) return -1;
    /* A frame header was read: finish it even past the caller's deadline. */
    if (len > 4u && xfer(s, m->rx + 4, len - 4u, 0, cicfw_clock_ms() + 1000u) != 1) return -1;
    if (cicfw_moip_parse(m->rx, len, m->tester, ev)) return -1;
    switch (ev->type) {
    case CICFW_MOIP_EV_VERSION: if (ev->a != 1) return -1; break;
    case CICFW_MOIP_EV_STATUS: if (ev->a >= 0) m->network = ev->a; break;
    case CICFW_MOIP_EV_REGISTRY:
        if (ev->a == 4) m->snapshot = 1;
        if (ev->a == 4 || ev->a < 2 || ev->b) m->gateway = ev->b;
        break;
    case CICFW_MOIP_EV_ERROR: m->most_error = (unsigned)ev->a; m->most_info = (unsigned)ev->b; break;
    default: break;
    }
    return 1;
}

void cicfw_moip_close(void *ctx)
{
    CicFwMoip *m = (CicFwMoip *)ctx;
    if (!m) return;
    if (m->sock >= 0) {
        CLOSESOCK((Sock)m->sock);
#ifdef _WIN32
        WSACleanup();
#endif
    }
    m->sock = -1; m->registered = 0;
}

int cicfw_moip_open(CicFwMoip *m, unsigned port, cicfw_u32 deadline)
{
    return cicfw_moip_open_as(m, port, CICFW_DIAG_TESTER, deadline);
}

int cicfw_moip_open_as(CicFwMoip *m, unsigned port, unsigned tester, cicfw_u32 deadline)
{
    static const Byte hello[] = {0, 8, 6, 0xdb, 0, 1, 0, 2};   /* version offer 1.2 */
    static const Byte regready[] = {0, 4, 1, 9};
    Byte model[] = {0, 8, 1, 0, 5, 6, 0, 0};
    struct sockaddr_in a; Sock s; int e = 0; CicFwMoipEvent ev;
    cicfw_u32 settle;
#ifdef _WIN32
    int el = sizeof e; WSADATA ws;
    if (WSAStartup(MAKEWORD(2, 2), &ws)) return -1;
#else
    socklen_t el = sizeof e;
#endif
    memset(m, 0, sizeof *m);
    m->sock = -1; m->network = -1;
    if (!tester || tester > 0xfeu) goto fail_noclose;
    m->tester = tester; model[6] = (Byte)tester;
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == BADSOCK) goto fail_noclose;
    m->sock = (long)s;
#ifndef _WIN32
    if (s >= FD_SETSIZE) goto fail;
#endif
    if (set_nonblock(s)) goto fail;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)(port ? port : CICFW_MOIP_PORT));
    a.sin_addr.s_addr = htonl(0x7f000001UL);
    if (connect(s, (struct sockaddr *)&a, sizeof a)) {
        if (!in_progress() || wait_sock(s, 1, deadline) <= 0 ||
            getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&e, &el) || e) goto fail;
    }
    if (xfer(s, (Byte *)hello, sizeof hello, 1, deadline) != 1) goto fail;
    if (xfer(s, (Byte *)regready, sizeof regready, 1, deadline) != 1) goto fail;
    /* Wait for the registry with 06/<tester> and network on (status 04). In
     * 1.7 the run that registered while network was still unknown (01) lost
     * its socket on TX; the run that saw 04 first could send. */
    while (!(m->snapshot && m->network == 1 && (m->gateway || tester != CICFW_DIAG_TESTER))) {
        int r = next_event(m, &ev, deadline);
        if (r < 0) goto fail;
        if (r == 0) { cicfw_moip_close(m); return m->network == 0 ? -2 : -3; }
    }
    m->listed = m->gateway;
    if (xfer(s, model, sizeof model, 1, deadline) != 1) goto fail;
    m->registered = 1;
    /* 1.6 observed 2 s before TX; replies came back. Keep that settle. */
    settle = cicfw_clock_ms() + 2000u;
    for (;;) {
        int r = next_event(m, &ev, settle);
        if (r < 0) goto fail;
        if (r == 0) break;
        if (m->network == 0) { cicfw_moip_close(m); return -2; }
        if (m->listed && !m->gateway) goto fail;
    }
    return 0;
fail:
    cicfw_moip_close(m);
    return -1;
fail_noclose:
#ifdef _WIN32
    WSACleanup();
#endif
    return -1;
}

int cicfw_moip_send(void *ctx, unsigned target, unsigned tester,
                    const unsigned char *req, unsigned n, cicfw_u32 deadline)
{
    CicFwMoip *m = (CicFwMoip *)ctx;
    Byte buf[14 + 128];
    int k;
    if (!m || m->sock < 0 || !m->registered || tester != m->tester) return -1;
    if (!request_ok(req, n)) return -1;
    k = cicfw_moip_build_request(buf, sizeof buf, m->tester, target, req, n);
    if (k < 0) return -1;
    m->most_error = 0; m->most_info = 0;
    return xfer((Sock)m->sock, buf, (unsigned)k, 1, deadline) == 1 ? 0 : -1;
}

int cicfw_moip_receive(void *ctx, CicFwDiagFrame *frame, cicfw_u32 deadline)
{
    CicFwMoip *m = (CicFwMoip *)ctx;
    CicFwMoipEvent ev;
    if (!m || m->sock < 0) return -1;
    for (;;) {
        int r = next_event(m, &ev, deadline);
        if (r <= 0) return r;
        if (m->network == 0 || (m->listed && !m->gateway)) return -1;
        if (ev.type == CICFW_MOIP_EV_ERROR) return -1;
        if (ev.type == CICFW_MOIP_EV_DIAG) { *frame = ev.frame; return 1; }
    }
}

int cicfw_diag_query(CicFwMoip *m, unsigned target, const unsigned char *req, unsigned n,
                     CicFwDiagFrame *reply, unsigned *nrc,
                     unsigned response_ms, unsigned pending_ms)
{
    cicfw_u32 deadline;
    unsigned guard;
    if (nrc) *nrc = 0;
    if (!request_ok(req, n)) return -1;
    if (m->sock < 0 && cicfw_moip_open_as(m, 0, m->tester ? m->tester : CICFW_DIAG_TESTER,
                                          cicfw_clock_ms() + 8000u)) return -1;
    if (cicfw_moip_send(m, target, m->tester, req, n, cicfw_clock_ms() + 1000u)) goto fail;
    deadline = cicfw_clock_ms() + response_ms;
    for (guard = 0; guard < 256u; guard++) {
        int r = cicfw_moip_receive(m, reply, deadline);
        if (r == 0) { cicfw_moip_close(m); return 2; }
        if (r < 0) goto fail;
        if (reply->source != target || reply->target != m->tester) continue;
        if (reply->size == 3 && reply->bytes[0] == 0x7f && reply->bytes[1] == req[0]) {
            if (reply->bytes[2] == 0x78) { deadline = cicfw_clock_ms() + pending_ms; continue; }
            if (nrc) *nrc = reply->bytes[2];
            return 1;
        }
        if (reply->size >= 1 && reply->bytes[0] == (unsigned char)(req[0] + 0x40)) return 0;
    }
fail:
    cicfw_moip_close(m);
    return -1;
}

int cicfw_diag_collect(CicFwMoip *m, unsigned target, const unsigned char *req, unsigned n,
                       CicFwDiagFrame *frames, unsigned max,
                       unsigned response_ms, unsigned idle_ms)
{
    cicfw_u32 deadline;
    unsigned count = 0, guard;
    if (!m || !frames || !max || !request_ok(req, n)) return -1;
    if (m->sock < 0) {
        if (cicfw_moip_open_as(m, 0, m->tester ? m->tester : CICFW_DIAG_TESTER,
                               cicfw_clock_ms() + 8000u)) return -1;
    }
    if (cicfw_moip_send(m, target, m->tester, req, n, cicfw_clock_ms() + 1000u)) goto fail;
    deadline = cicfw_clock_ms() + response_ms;
    for (guard = 0; guard < 1024u && count < max; guard++) {
        CicFwDiagFrame f;
        int r = cicfw_moip_receive(m, &f, deadline);
        if (r == 0) break;
        if (r < 0) goto fail;
        if (f.target != m->tester || !f.size) continue;
        if (f.size == 3 && f.bytes[0] == 0x7f && f.bytes[1] == req[0]) {
            if (f.bytes[2] == 0x78) { deadline = cicfw_clock_ms() + 5000u; continue; }
        } else if (f.bytes[0] != (unsigned char)(req[0] + 0x40)) {
            continue;
        }
        frames[count++] = f;
        deadline = cicfw_clock_ms() + idle_ms;
    }
    return (int)count;
fail:
    cicfw_moip_close(m);
    return -1;
}
