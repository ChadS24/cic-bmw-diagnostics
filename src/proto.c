#include "proto.h"
#include <string.h>

const unsigned char BD_REQ_KWP_IDENT[2] = {0x1a, 0x80};
const unsigned char BD_REQ_KWP_DTC[4] = {0x18, 0x02, 0xff, 0xff};
const unsigned char BD_REQ_KWP_CLEAR[3] = {0x14, 0xff, 0x00};
const unsigned char BD_REQ_UDS_IDENT[3] = {0x22, 0xf1, 0x50};
const unsigned char BD_REQ_UDS_DTC[3] = {0x19, 0x02, 0xff};
const unsigned char BD_REQ_UDS_CLEAR[4] = {0x14, 0xff, 0xff, 0xff};

int bd_ident_kwp(const unsigned char *r, unsigned n, unsigned *diag, char var[5])
{
    static const char hex[] = "0123456789ABCDEF";
    if (!r || n < 14u || r[0] != 0x5a || r[1] != 0x80) return -1;
    *diag = (unsigned)r[10] << 8 | r[11];
    var[0] = hex[r[12] >> 4]; var[1] = hex[r[12] & 15u];
    var[2] = hex[r[13] >> 4]; var[3] = hex[r[13] & 15u]; var[4] = 0;
    return 0;
}

int bd_ident_uds(const unsigned char *r, unsigned n, unsigned long *index)
{
    if (!r || n != 6u || r[0] != 0x62 || r[1] != 0xf1 || r[2] != 0x50) return -1;
    *index = (unsigned long)r[3] << 16 | (unsigned long)r[4] << 8 | r[5];
    return 0;
}

int bd_dtc_kwp(const unsigned char *r, unsigned n, BdDtc *out, unsigned max, unsigned *total)
{
    unsigned i, count;
    if (!r || n < 2u || r[0] != 0x58 || n != 2u + 3u * r[1]) return -1;
    count = r[1];
    if (total) *total = count;
    for (i = 0; i < count && i < max; i++) {
        out[i].code = (unsigned long)r[2 + 3 * i] << 8 | r[3 + 3 * i];
        out[i].status = r[4 + 3 * i];
    }
    return (int)(count < max ? count : max);
}

int bd_dtc_uds(const unsigned char *r, unsigned n, BdDtc *out, unsigned max, unsigned *total)
{
    unsigned i, count;
    if (!r || n < 3u || r[0] != 0x59 || r[1] != 0x02 || (n - 3u) % 4u) return -1;
    count = (n - 3u) / 4u;
    if (total) *total = count;
    for (i = 0; i < count && i < max; i++) {
        const unsigned char *p = r + 3 + 4 * i;
        out[i].code = (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2];
        out[i].status = p[3];
    }
    return (int)(count < max ? count : max);
}
