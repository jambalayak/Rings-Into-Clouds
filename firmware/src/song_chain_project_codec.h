/* SPDX-License-Identifier: GPL-3.0-only
 * Native two-lane song-chain arrangement codec. Source performances remain
 * in their referenced native project slots and are not duplicated here.
 * Fixed 49-byte payload keeps the complete project envelope fixed-size. */
#ifndef RIC_SONG_CHAIN_PROJECT_CODEC_H
#define RIC_SONG_CHAIN_PROJECT_CODEC_H
#include <stddef.h>
#include <stdint.h>
#define RIC_SONG_CHAIN_ROWS 16u
#define RIC_SONG_CHAIN_SILENT 4u
#define RIC_SONG_CHAIN_ROW_SIZE 3u
#define RIC_SONG_CHAIN_MAX_SIZE (1u + RIC_SONG_CHAIN_ROWS * RIC_SONG_CHAIN_ROW_SIZE)
#define RIC_SONG_CHAIN_PROJECT_CODEC_SIZE RIC_SONG_CHAIN_MAX_SIZE
typedef struct {
    uint8_t rings_slot;
    uint8_t drums_slot;
    uint8_t repeat;
} ric_song_chain_row_t;
typedef struct {
    uint8_t count;
    ric_song_chain_row_t row[RIC_SONG_CHAIN_ROWS];
} ric_song_chain_state_t;
static inline int ric_song_chain_valid(const ric_song_chain_state_t *s)
{
    size_t i;
    if (!s || s->count > RIC_SONG_CHAIN_ROWS) return 0;
    for (i=0;i<s->count;i++)
        if (s->row[i].rings_slot > RIC_SONG_CHAIN_SILENT ||
            s->row[i].drums_slot > RIC_SONG_CHAIN_SILENT ||
            !s->row[i].repeat || s->row[i].repeat > 16u) return 0;
    return 1;
}
/* Fixed 49-byte section: count, used rows, then zero-filled unused rows. */
static inline int ric_song_chain_encode(uint8_t *out,size_t capacity,
                                        const ric_song_chain_state_t *s,size_t *written)
{
    size_t i,n;
    if (!out || !written || !ric_song_chain_valid(s)) return 0;
    n=RIC_SONG_CHAIN_PROJECT_CODEC_SIZE;
    if (capacity<n) return 0;
    for(i=0;i<n;i++) out[i]=0;
    out[0]=s->count;
    for(i=0;i<s->count;i++) {
        out[1u+3u*i]=s->row[i].rings_slot;
        out[2u+3u*i]=s->row[i].drums_slot;
        out[3u+3u*i]=s->row[i].repeat;
    }
    *written=n;
    return 1;
}
/* Exact fixed length, zero padding and all rows validate before destination changes. */
static inline int ric_song_chain_decode(const uint8_t *in,size_t n,ric_song_chain_state_t *out)
{
    ric_song_chain_state_t staged;
    size_t i;
    if(!in||!out||n!=RIC_SONG_CHAIN_PROJECT_CODEC_SIZE||in[0]>RIC_SONG_CHAIN_ROWS) return 0;
    staged=(ric_song_chain_state_t){0};
    staged.count=in[0];
    for(i=0;i<staged.count;i++) {
        staged.row[i].rings_slot=in[1u+3u*i];
        staged.row[i].drums_slot=in[2u+3u*i];
        staged.row[i].repeat=in[3u+3u*i];
    }
    if(!ric_song_chain_valid(&staged)) return 0;
    for(i=1u+3u*staged.count;i<n;i++) if(in[i]!=0u) return 0;
    *out=staged;
    return 1;
}
#endif
