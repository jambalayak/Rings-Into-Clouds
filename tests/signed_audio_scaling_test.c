/* SPDX-License-Identifier: GPL-3.0-only */
/* Fixed arithmetic vectors from 1.6.1, also run with strict UBSan. Negative
 * DC/lowcut feedback must retain its exact values. */
#define main hostsim_main
#include "hostsim.c"
#undef main

static uint32_t failures;
static void expect(const char *name, int ok)
{
    printf("signed scaling: %-58s %s\n", name, ok ? "PASS" : "FAIL");
    failures += !ok;
}
int main(void)
{
        int32_t dc = 10000, err = 0;
        int32_t out = dc_block(0, &dc, &err);
        expect("DC negative feedback remainder", out == -156 && dc == 9997 && err == 2288);
        dc = err = 0; out = dc_block(-1, &dc, &err);
        expect("DC negative input preserves error feedback", out == -1 && dc == -1 && err == 4032);
        dc = err = 0; out = dc_block(-32768, &dc, &err);
        expect("DC negative full-scale input", out == -32760 && dc == -512 && err == 0);
        dc = 100; err = 0; out = lowcut1(0, &dc, &err, 4);
        expect("lowcut negative feedback remainder", out == -93 && dc == 93 && err == 12);
        dc = err = 0; out = lowcut1(-32768, &dc, &err, 6);
        expect("lowcut negative full-scale input", out == -32256 && dc == -512 && err == 0);
    }
    puts(failures ? "SIGNED AUDIO SCALING FAILED" : "SIGNED AUDIO SCALING PASSED");
    return failures != 0;
}
