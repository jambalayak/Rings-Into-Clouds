/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/src/project_native.h"

static int check(const char *name, int ok)
{
    printf("%-58s %s\n", name, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
int main(void)
{
    uint8_t wire[128], restored[64], payload[32];
    const uint8_t original[] = {0x52,0x49,0x4E,0x47,0x53,0x4D,0x41,0x52,
                                0x42,0x4C,0x45,0x53,0x43,0x4C,0x4F,0x55,
                                0x44,0x53,0x44,0x52,0x55,0x4D,0x53};
    size_t written = 0, restored_size = 0;
    int bad = 0;
    (void)payload;
    memset(wire, 0xA5, sizeof wire);
    memset(restored, 0x5A, sizeof restored);
    bad += check("native RICP envelope packs explicit little-endian header",
        ric_project_pack(wire,sizeof wire,original,sizeof original,&written) &&
        written == RIC_PROJECT_HEADER_SIZE + sizeof original &&
        ric_project_get32(wire) == RIC_PROJECT_MAGIC &&
        ric_project_get16(wire+4u) == RIC_PROJECT_VERSION &&
        ric_project_get16(wire+6u) == RIC_PROJECT_HEADER_SIZE &&
        ric_project_get32(wire+8u) == sizeof original);
    bad += check("native payload round-trips byte-for-byte",
        ric_project_unpack(wire,written,restored,sizeof restored,&restored_size) &&
        restored_size == sizeof original && memcmp(restored,original,sizeof original) == 0);
    bad += check("known CRC-32/IEEE vector",
        (ric_project_crc32_update(0xFFFFFFFFu,(const uint8_t *)"123456789",9u) ^
         0xFFFFFFFFu) == 0xCBF43926u);
    {
        uint8_t damaged[128], untouched[64];
        size_t out_n = 777u;
        memcpy(damaged,wire,written);
        damaged[RIC_PROJECT_HEADER_SIZE+3u] ^= 0x80u;
        memset(untouched,0xC3,sizeof untouched);
        bad += check("payload corruption rejected before output is modified",
            !ric_project_unpack(damaged,written,untouched,sizeof untouched,&out_n) &&
            out_n == 777u && untouched[0] == 0xC3u);
        memcpy(damaged,wire,written); damaged[12] ^= 1u;
        bad += check("header checksum corruption rejected",
            !ric_project_unpack(damaged,written,untouched,sizeof untouched,&out_n));
    }
    {
        uint8_t bad_magic[128], bad_version[128], bad_size[128];
        memcpy(bad_magic,wire,written); bad_magic[0] ^= 1u;
        memcpy(bad_version,wire,written); bad_version[4] = 2u;
        memcpy(bad_size,wire,written); bad_size[6] = 0u; bad_size[7] = 0u;
        bad += check("wrong magic, unknown version and header size rejected",
            !ric_project_unpack(bad_magic,written,restored,sizeof restored,&restored_size) &&
            !ric_project_unpack(bad_version,written,restored,sizeof restored,&restored_size) &&
            !ric_project_unpack(bad_size,written,restored,sizeof restored,&restored_size));
    }
    bad += check("truncated, trailing and undersized destination rejected",
        !ric_project_unpack(wire,written-1u,restored,sizeof restored,&restored_size) &&
        !ric_project_unpack(wire,written+1u,restored,sizeof restored,&restored_size) &&
        !ric_project_unpack(wire,written,restored,sizeof original-1u,&restored_size));
    bad += check("pack rejects null, empty and insufficient-capacity inputs",
        !ric_project_pack(NULL,sizeof wire,original,sizeof original,&written) &&
        !ric_project_pack(wire,sizeof wire,original,0u,&written) &&
        !ric_project_pack(wire,RIC_PROJECT_HEADER_SIZE,original,sizeof original,&written));
    return bad ? 1 : 0;
}
