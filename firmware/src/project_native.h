/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
#ifndef RIC_PROJECT_NATIVE_H
#define RIC_PROJECT_NATIVE_H
#include <stdint.h>
#include <stddef.h>

/* Native RINGS INTO CLOUDS envelope. Payload schema is separate from transport. */
static inline void ric_project_move_bytes(uint8_t *dst, const uint8_t *src, size_t n)
{
    size_t i;
    uintptr_t d = (uintptr_t)dst, s = (uintptr_t)src;
    if (d <= s || d - s >= n) {
        for (i = 0; i < n; ++i) dst[i] = src[i];
    } else {
        for (i = n; i != 0u; --i) dst[i - 1u] = src[i - 1u];
    }
}
#define RIC_PROJECT_MAGIC       0x50434952u /* "RICP", little-endian */
#define RIC_PROJECT_VERSION    1u
#define RIC_PROJECT_HEADER_SIZE 16u

static inline void ric_project_put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}
static inline void ric_project_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline uint16_t ric_project_get16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline uint32_t ric_project_get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint32_t ric_project_crc32_update(uint32_t crc, const uint8_t *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        uint32_t bit;
        crc ^= p[i];
        for (bit = 0; bit < 8u; bit++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return crc;
}
static inline uint32_t ric_project_crc32(const uint8_t *header12, const uint8_t *payload, size_t n)
{
    uint32_t crc = ric_project_crc32_update(0xFFFFFFFFu, header12, 12u);
    crc = ric_project_crc32_update(crc, payload, n);
    return crc ^ 0xFFFFFFFFu;
}

/* Writes one complete envelope; callers encode state into a staging buffer first. */
static inline int ric_project_pack(uint8_t *dst, size_t capacity,
                                   const uint8_t *payload, size_t payload_size,
                                   size_t *written)
{
    uint32_t crc;
    if (!dst || !payload || !written || !payload_size || payload_size > UINT32_MAX ||
        capacity < RIC_PROJECT_HEADER_SIZE ||
        payload_size > capacity - RIC_PROJECT_HEADER_SIZE)
        return 0;
    ric_project_move_bytes(dst + RIC_PROJECT_HEADER_SIZE, payload, payload_size);
    ric_project_put32(dst, RIC_PROJECT_MAGIC);
    ric_project_put16(dst + 4u, RIC_PROJECT_VERSION);
    ric_project_put16(dst + 6u, RIC_PROJECT_HEADER_SIZE);
    ric_project_put32(dst + 8u, (uint32_t)payload_size);
    crc = ric_project_crc32(dst, dst + RIC_PROJECT_HEADER_SIZE, payload_size);
    ric_project_put32(dst + 12u, crc);
    *written = RIC_PROJECT_HEADER_SIZE + payload_size;
    return 1;
}

/* Validates the entire envelope before copying any payload bytes. */
static inline int ric_project_unpack(const uint8_t *src, size_t src_size,
                                     uint8_t *payload, size_t payload_capacity,
                                     size_t *payload_size)
{
    uint32_t n, expected, actual;
    if (!src || !payload || !payload_size || src_size < RIC_PROJECT_HEADER_SIZE)
        return 0;
    if (ric_project_get32(src) != RIC_PROJECT_MAGIC ||
        ric_project_get16(src + 4u) != RIC_PROJECT_VERSION ||
        ric_project_get16(src + 6u) != RIC_PROJECT_HEADER_SIZE)
        return 0;
    n = ric_project_get32(src + 8u);
    if (!n || (size_t)n != src_size - RIC_PROJECT_HEADER_SIZE ||
        (size_t)n > payload_capacity)
        return 0;
    expected = ric_project_get32(src + 12u);
    actual = ric_project_crc32(src, src + RIC_PROJECT_HEADER_SIZE, n);
    if (actual != expected)
        return 0;
    ric_project_move_bytes(payload, src + RIC_PROJECT_HEADER_SIZE, n);
    *payload_size = n;
    return 1;
}
#
/* Validate an envelope and return a read-only payload view without copying.
 * The view aliases src and remains valid only while src remains unchanged. */
static inline int ric_project_unpack_view(const uint8_t *src,size_t src_size,
                                          const uint8_t **payload,size_t *payload_size)
{
    uint32_t n,expected,actual;
    if(!src||!payload||!payload_size||src_size<RIC_PROJECT_HEADER_SIZE)return 0;
    if(ric_project_get32(src)!=RIC_PROJECT_MAGIC||
       ric_project_get16(src+4u)!=RIC_PROJECT_VERSION||
       ric_project_get16(src+6u)!=RIC_PROJECT_HEADER_SIZE)return 0;
    n=ric_project_get32(src+8u);
    if(!n||(size_t)n!=src_size-RIC_PROJECT_HEADER_SIZE)return 0;
    expected=ric_project_get32(src+12u);
    actual=ric_project_crc32(src,src+RIC_PROJECT_HEADER_SIZE,n);
    if(actual!=expected)return 0;
    *payload=src+RIC_PROJECT_HEADER_SIZE;
    *payload_size=(size_t)n;
    return 1;
}
#endif
