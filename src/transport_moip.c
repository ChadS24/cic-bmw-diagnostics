#include "transport_moip.h"
#include "cicfw/diag.h"
#include <string.h>

static CicFwMoip g_moip;
static int g_open;

static int t_open(void *ctx, int allow_clear)
{
    (void)ctx; (void)allow_clear;   /* CFW always allows clear-all; app.c gates it */
    if (g_open) { cicfw_moip_close(&g_moip); g_open = 0; }
    if (cicfw_moip_open(&g_moip, 0, cicfw_clock_ms() + 10000u)) return -1;
    g_open = 1;
    return 0;
}

/* Like cicfw_diag_query but a timeout keeps the session open: a scan probes many
 * absent addresses and a reopen costs about 2 s each. */
static int t_query(void *ctx, unsigned target, const unsigned char *req, unsigned n,
                   unsigned char *resp, unsigned *rn, unsigned *nrc, unsigned timeout_ms)
{
    CicFwDiagFrame f;
    cicfw_u32 deadline;
    unsigned guard;
    (void)ctx;
    *nrc = 0;
    if (!g_open) return -1;
    if (cicfw_moip_send(&g_moip, target, g_moip.tester, req, n, cicfw_clock_ms() + 1000u)) goto fail;
    deadline = cicfw_clock_ms() + timeout_ms;
    for (guard = 0; guard < 256u; guard++) {
        int r = cicfw_moip_receive(&g_moip, &f, deadline);
        if (r == 0) return 2;
        if (r < 0) goto fail;
        if (f.source != target || f.target != g_moip.tester || !f.size) continue;
        if (f.size == 3 && f.bytes[0] == 0x7f && f.bytes[1] == req[0]) {
            if (f.bytes[2] == 0x78) { deadline = cicfw_clock_ms() + 5000u; continue; }
            *nrc = f.bytes[2];
            *rn = f.size; memcpy(resp, f.bytes, f.size);
            return 1;
        }
        if (f.bytes[0] == (unsigned char)(req[0] + 0x40)) {
            *rn = f.size > 512u ? 512u : f.size;
            memcpy(resp, f.bytes, *rn);
            return 0;
        }
    }
fail:
    cicfw_moip_close(&g_moip);
    g_open = 0;
    return -1;
}

static void t_close(void *ctx)
{
    (void)ctx;
    if (g_open) cicfw_moip_close(&g_moip);
    g_open = 0;
}

void bd_moip_transport(BdTransport *t)
{
    t->open = t_open; t->query = t_query; t->close = t_close; t->ctx = NULL;
}
