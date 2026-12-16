#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_owner_state.h"
int main(void)
{
    ric_rings_midi_owner_state_t s;
    ric_rings_midi_released_owner_t out;
    ric_rings_midi_bulk_release_t mask;
    uint8_t notes[4];
    uint32_t ch, src, i;
    ric_rings_midi_owner_state_init(&s);
    assert(sizeof(s) == 704u);
    /* All 2,048 ordinary owners fit in a 256-byte bitmap. */
    for (ch=0; ch<16u; ++ch) for (src=0; src<128u; ++src) {
        notes[0]=(uint8_t)src;
        assert(ric_rings_midi_owner_state_on(&s,ch,src,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
    }
    for (ch=0; ch<16u; ++ch) for (src=0; src<128u; ++src)
        assert(ric_rings_midi_owner_state_active(&s,ch,src));
    for (src=0; src<128u; ++src)
        assert(ric_rings_midi_owner_state_pitch_owners(&s,src) == 16u);
    assert(ric_rings_midi_owner_state_off(&s,15u,127u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(out.channel==15u && out.source_note==127u && out.notes[0]==127u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,127u) == 15u);
    assert(ric_rings_midi_owner_state_off(&s,15u,127u,&out)==RIC_RINGS_MIDI_OWNER_NOT_ACTIVE);
    /* Channel is part of identity. */
    ric_rings_midi_owner_state_init(&s); notes[0]=60u;
    assert(ric_rings_midi_owner_state_on(&s,0u,60u,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
    assert(ric_rings_midi_owner_state_on(&s,1u,60u,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
    assert(ric_rings_midi_owner_state_off(&s,0u,60u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(ric_rings_midi_owner_state_active(&s,1u,60u));
    /* Exactly 24 transformed chord snapshots are sufficient: producer
     * MCHORD_N also caps transformed records at 24 and falls back to root. */
    ric_rings_midi_owner_state_init(&s);
    for (i=0; i<24u; ++i) {
        uint8_t root=(uint8_t)(40u+i);
        notes[0]=root; notes[1]=(uint8_t)(root+4u); notes[2]=(uint8_t)(root+7u);
        assert(ric_rings_midi_owner_state_on(&s,i/16u,root,notes,3u)==RIC_RINGS_MIDI_OWNER_OK);
    }
    /* Three distinct chord owners share output pitch 51. */
    assert(ric_rings_midi_owner_state_pitch_owners(&s,51u) == 3u);
    notes[0]=80u; notes[1]=84u; notes[2]=87u;
    assert(ric_rings_midi_owner_state_on(&s,1u,80u,notes,3u)==RIC_RINGS_MIDI_OWNER_FULL);
    assert(!ric_rings_midi_owner_state_active(&s,1u,80u));
    assert(ric_rings_midi_owner_state_off(&s,0u,47u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(out.note_count==3u && out.notes[0]==47u && out.notes[1]==51u && out.notes[2]==54u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,51u) == 2u);
    /* Single-note scale transformations also require saved exceptions. */
    notes[0]=39u;
    assert(ric_rings_midi_owner_state_on(&s,1u,38u,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
    assert(ric_rings_midi_owner_state_off(&s,1u,38u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(out.note_count==1u && out.notes[0]==39u);
    /* Bulk release names source-note identities, then resolves saved chord. */
    ric_rings_midi_owner_state_init(&s);
    notes[0]=60u; notes[1]=64u; notes[2]=67u;
    assert(ric_rings_midi_owner_state_on(&s,2u,60u,notes,3u)==RIC_RINGS_MIDI_OWNER_OK);
    notes[0]=61u;
    assert(ric_rings_midi_owner_state_on(&s,2u,61u,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
    ric_rings_midi_owner_mask_clear(mask.owners);
    assert(ric_rings_midi_owner_mask_set(mask.owners,60u));
    assert(ric_rings_midi_owner_mask_set(mask.owners,61u));
    mask.sample_offset=12u; mask.channel=2u; mask.reserved=0u;
    assert(ric_rings_midi_owner_state_mask_valid(&s,&mask,128u));
    /* A corrupt pitch count invalidates the entire bulk operation before
     * the first owner is released; restoring it makes the same mask valid. */
    --s.pitch_owners[64u];
    assert(!ric_rings_midi_owner_state_mask_valid(&s,&mask,128u));
    assert(ric_rings_midi_owner_state_active(&s,2u,60u));
    assert(ric_rings_midi_owner_state_active(&s,2u,61u));
    ++s.pitch_owners[64u];
    assert(ric_rings_midi_owner_state_mask_valid(&s,&mask,128u));
    assert(ric_rings_midi_owner_state_release_mask_note(&s,&mask,60u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(out.note_count==3u && out.notes[0]==60u && out.notes[1]==64u && out.notes[2]==67u);
    assert(ric_rings_midi_owner_state_release_mask_note(&s,&mask,61u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(out.note_count==1u && out.notes[0]==61u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,60u) == 0u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,64u) == 0u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,67u) == 0u);
    notes[0]=62u; notes[1]=62u;
    assert(ric_rings_midi_owner_state_on(&s,0u,62u,notes,2u)==RIC_RINGS_MIDI_OWNER_INVALID);
    assert(!ric_rings_midi_owner_state_active(&s,0u,62u));

    /* All 2,048 legal identities can be active simultaneously. Ordinary
     * source-note owners contribute 16 independent owners to each pitch. */
    ric_rings_midi_owner_state_init(&s);
    for(uint32_t ch=0;ch<16u;++ch)
        for(uint32_t src=0;src<128u;++src) {
            notes[0]=(uint8_t)src;
            assert(ric_rings_midi_owner_state_on(&s,ch,src,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
        }
    for(uint32_t src=0;src<128u;++src)
        assert(ric_rings_midi_owner_state_pitch_owners(&s,src)==16u);
    for(uint32_t ch=0;ch<16u;++ch)
        for(uint32_t src=0;src<128u;++src)
            assert(ric_rings_midi_owner_state_off(&s,ch,src,&out)==RIC_RINGS_MIDI_OWNER_OK);
    for(uint32_t src=0;src<128u;++src)
        assert(ric_rings_midi_owner_state_pitch_owners(&s,src)==0u);

    /* Maximum possible overlap on one pitch: the 16 channel owners of source
     * note 60 plus all 24 saved chord exceptions transformed onto pitch 60. */
    ric_rings_midi_owner_state_init(&s);
    notes[0]=60u;
    for(uint32_t ch=0;ch<16u;++ch)
        assert(ric_rings_midi_owner_state_on(&s,ch,60u,notes,1u)==RIC_RINGS_MIDI_OWNER_OK);
    notes[0]=60u; notes[1]=64u;
    for(uint32_t src=0;src<24u;++src)
        assert(ric_rings_midi_owner_state_on(&s,0u,src,notes,2u)==RIC_RINGS_MIDI_OWNER_OK);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,60u)==40u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,64u)==24u);
    for(uint32_t ch=0;ch<16u;++ch)
        assert(ric_rings_midi_owner_state_off(&s,ch,60u,&out)==RIC_RINGS_MIDI_OWNER_OK);
    for(uint32_t src=0;src<24u;++src)
        assert(ric_rings_midi_owner_state_off(&s,0u,src,&out)==RIC_RINGS_MIDI_OWNER_OK);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,60u)==0u);
    assert(ric_rings_midi_owner_state_pitch_owners(&s,64u)==0u);
    puts("Rings compact MIDI owner state: PASS");
    return 0;
}
