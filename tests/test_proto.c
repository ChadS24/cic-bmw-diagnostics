#include "proto.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
int main(void)
{
    unsigned diag, total = 0;
    unsigned long idx;
    char var[5];
    BdDtc d[4];
    unsigned char dde[14] = {0x5a,0x80,0,0,8,0x51,2,0x21,0,2,0x00,0x10,0x57,0x44};
    CHECK(!bd_ident_kwp(dde, sizeof dde, &diag, var) && diag == 0x10 && !strcmp(var, "5744"));
    CHECK(bd_ident_kwp(dde, 13, &diag, var) < 0);
    { unsigned char u[6] = {0x62,0xf1,0x50,0x0f,0x10,0x50};
      CHECK(!bd_ident_uds(u, 6, &idx) && idx == 0x0f1050UL); CHECK(bd_ident_uds(u, 5, &idx) < 0); }
    { unsigned char k[] = {0x58,2,0x4a,0x5e,0x21,0x40,0xe9,0x21};
      CHECK(bd_dtc_kwp(k, sizeof k, d, 4, &total) == 2 && total == 2 && d[0].code == 0x4a5e && d[1].code == 0x40e9 && d[1].status == 0x21);
      CHECK(bd_dtc_kwp(k, sizeof k - 1, d, 4, &total) < 0);
      CHECK(bd_dtc_kwp(k, sizeof k, d, 1, &total) == 1 && total == 2); }
    { unsigned char u[] = {0x59,2,0xff,0x02,0x00,0x00,0x09,0xa0,0x12,0x34,0x28};
      CHECK(bd_dtc_uds(u, sizeof u, d, 4, &total) == 2 && d[0].code == 0x20000 && d[1].code == 0xa01234 && BD_UDS_FAILED(d[0].status) && !BD_UDS_FAILED(d[1].status));
      CHECK(bd_dtc_uds(u, sizeof u - 1, d, 4, &total) < 0); }
    {   /* The request asks for faults only; codes that were just never tested do not count. */
        static unsigned char u[3 + 4 * 100] = {0x59,2,0xff};
        unsigned i;
        for (i = 0; i < 100; i++) { u[3 + 4 * i + 2] = (unsigned char)i; u[3 + 4 * i + 3] = i % 2 ? 0x50 : 0x40; }
        u[3 + 4 * 70 + 3] = 0x2f; u[3 + 4 * 90 + 3] = 0x44;
        CHECK(!memcmp(BD_REQ_UDS_DTC, "\x19\x02\x0c", 3));
        CHECK(bd_dtc_uds(u, sizeof u, d, 4, &total) == 2 && total == 2 && d[0].code == 70 && d[1].code == 90);
        CHECK(bd_dtc_uds(u, sizeof u, d, 1, &total) == 1 && total == 2);
    }
    printf(fails ? "test_proto FAILED\n" : "test_proto OK\n");
    return fails;
}
