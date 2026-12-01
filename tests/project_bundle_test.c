#include <stdio.h>
#include <string.h>
#include "../firmware/src/project_bundle.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
static void init_state(ric_project_bundle_state_t *s){unsigned i,j;memset(s,0,sizeof *s);
 s->rings.structure=.12f;s->rings.brightness=.8f;s->rings.damping=.4f;s->rings.position=.6f;s->rings.model=4u;s->rings.polyphony=4u;
 marbles_control_init(&s->marbles_control);s->marbles_control.bank=MARBLES_BANK_RANDOM;s->marbles_control.value[MARBLES_RANDOM_T]=12345u;
 marbles_engine_init(&s->marbles_engine,0x12345678u);s->marbles_engine.step=7u;s->marbles_engine.memory_count=4u;
 for(i=0;i<4;i++){s->marbles_engine.memory_note[i]=(uint8_t)(60u+i);s->marbles_engine.memory_gate[i]=(uint8_t)(i&1u);}
 s->clouds.params.position=.1f;s->clouds.params.size=.8f;s->clouds.params.pitch=-12.f;s->clouds.params.density=.4f;s->clouds.params.texture=.5f;s->clouds.params.dry_wet=.7f;s->clouds.params.stereo_spread=.6f;s->clouds.params.feedback=.2f;s->clouds.params.reverb=.3f;s->clouds.params.freeze=1u;s->clouds.mode=3u;s->clouds.bypass=0u;s->clouds.quality=0u;
 s->drums.engine_params[0]=2u;s->drums.engine_params[1]=64u;s->drums.engine_params[2]=70u;s->drums.engine_params[3]=50u;s->drums.engine_params[4]=60u;s->drums.engine_params[5]=80u;s->drums.engine_params[6]=1u;s->drums.engine_params[7]=90u;
 for(i=0;i<8;i++)s->drums.lane_level[i]=(uint8_t)(80u+i);
 for(i=0;i<64;i++){s->drums.step[i].n=(uint8_t)(i%5u);s->drums.step[i].time=(uint8_t)(i%3u);s->drums.step[i].velocity=100u;s->drums.step[i].hit=(uint8_t)(i*3u);s->drums.step[i].accent=(uint8_t)(s->drums.step[i].hit&0x55u);s->drums.step[i].probability=(uint8_t)(i%113u);for(j=0;j<4;j++)s->drums.step[i].note[j]=(uint8_t)(36u+j);}
 memcpy(s->global.name,"RIC SONG 01",11u);s->global.bpm=128u;s->global.swing=12u;s->global.clock=0u;s->global.tune=0;s->global.midi_route=5u;s->global.track_channel[0]=2u;s->global.track_channel[1]=17u;
 s->song.count=3u;s->song.row[0]=(ric_song_chain_row_t){0u,1u,1u};s->song.row[1]=(ric_song_chain_row_t){4u,2u,8u};s->song.row[2]=(ric_song_chain_row_t){3u,4u,16u};
 s->sequence.rings=(ric_sequence_timing_t){16,2,0,64,1,0};s->sequence.drums=(ric_sequence_timing_t){16,2,0,64,1,0};
 for(i=0;i<64u;i++){s->sequence.rings_step[i].note[0]=(uint8_t)(48u+i%24u);s->sequence.rings_step[i].n=1u;s->sequence.rings_step[i].velocity=100u;}
 s->motion.count=2u;s->motion.on=3u;s->motion.event[0]=(ric_motion_event_t){0u,10u,32};s->motion.event[1]=(ric_motion_event_t){64u,0x8bu,-12};
}
static int same(const ric_project_bundle_state_t*a,const ric_project_bundle_state_t*b){unsigned i;
 if(ric_rings_float_bits(a->rings.structure)!=ric_rings_float_bits(b->rings.structure)||ric_rings_float_bits(a->rings.brightness)!=ric_rings_float_bits(b->rings.brightness)||ric_rings_float_bits(a->rings.damping)!=ric_rings_float_bits(b->rings.damping)||ric_rings_float_bits(a->rings.position)!=ric_rings_float_bits(b->rings.position)||a->rings.model!=b->rings.model||a->rings.polyphony!=b->rings.polyphony||a->rings.bypass!=b->rings.bypass)return 0;
 if(memcmp(a->marbles_control.value,b->marbles_control.value,sizeof a->marbles_control.value)||a->marbles_control.bank!=b->marbles_control.bank||a->marbles_control.enabled!=b->marbles_control.enabled||a->marbles_engine.rng!=b->marbles_engine.rng||a->marbles_engine.step!=b->marbles_engine.step||a->marbles_engine.memory_count!=b->marbles_engine.memory_count||memcmp(a->marbles_engine.memory_note,b->marbles_engine.memory_note,sizeof a->marbles_engine.memory_note)||memcmp(a->marbles_engine.memory_gate,b->marbles_engine.memory_gate,sizeof a->marbles_engine.memory_gate))return 0;
 if(!ric_clouds_project_valid(&a->clouds)||!ric_clouds_project_valid(&b->clouds))return 0;
 {const float x[9]={a->clouds.params.position,a->clouds.params.size,a->clouds.params.pitch,a->clouds.params.density,a->clouds.params.texture,a->clouds.params.dry_wet,a->clouds.params.stereo_spread,a->clouds.params.feedback,a->clouds.params.reverb};
  const float y[9]={b->clouds.params.position,b->clouds.params.size,b->clouds.params.pitch,b->clouds.params.density,b->clouds.params.texture,b->clouds.params.dry_wet,b->clouds.params.stereo_spread,b->clouds.params.feedback,b->clouds.params.reverb};
  for(i=0;i<9;i++)if(ric_clouds_float_bits(x[i])!=ric_clouds_float_bits(y[i]))return 0;}
 if(a->clouds.params.freeze!=b->clouds.params.freeze||a->clouds.mode!=b->clouds.mode||a->clouds.bypass!=b->clouds.bypass||a->clouds.quality!=b->clouds.quality)return 0;
 if(memcmp(&a->drums,&b->drums,sizeof a->drums)||memcmp(&a->global,&b->global,sizeof a->global)||a->song.count!=b->song.count||memcmp(a->song.row,b->song.row,sizeof a->song.row)||memcmp(&a->sequence,&b->sequence,sizeof a->sequence)||memcmp(&a->motion,&b->motion,sizeof a->motion)) return 0;
 return 1;
}
int main(void){ric_project_bundle_state_t a,b,old,scratch;uint8_t bytes[RIC_PROJECT_BUNDLE_SIZE],payload[RIC_PROJECT_BUNDLE_PAYLOAD_SIZE],workspace_payload[RIC_PROJECT_BUNDLE_PAYLOAD_SIZE],badbytes[RIC_PROJECT_BUNDLE_SIZE];size_t written=0,payload_size=0;int bad=0;
 init_state(&a);memset(&b,0,sizeof b);
 bad+=check("complete eight-section native project encodes",ric_project_bundle_encode(bytes,sizeof bytes,&a,&written)&&written==sizeof bytes);
 bad+=check("Rings, Marbles, Clouds, Drums, Global, Song, Sequencing and Motion all round-trip",ric_project_bundle_decode(bytes,written,&b)&&same(&a,&b));old=b;
 memset(&scratch,0xA5,sizeof scratch);bad+=check("caller-workspace decoder round-trips without bundle-sized local staging",ric_project_bundle_decode_scratch(bytes,written,workspace_payload,sizeof workspace_payload,&scratch)&&same(&a,&scratch));
 memset(&scratch,0xA5,sizeof scratch);bad+=check("zero-copy workspace decoder validates envelope and sections",ric_project_bundle_decode_view(bytes,written,&scratch)&&same(&a,&scratch));
 bad+=check("truncated complete project rejected without changing destination",!ric_project_bundle_decode(bytes,written-1u,&b)&&same(&old,&b));
 bad+=check("bad envelope checksum rejected without changing destination",(memcpy(badbytes,bytes,sizeof bytes),badbytes[sizeof badbytes-1u]^=1u,!ric_project_bundle_decode(badbytes,sizeof badbytes,&b)&&same(&old,&b)));
 bad+=check("complete project payload size is fixed and bounded",ric_project_unpack(bytes,written,payload,sizeof payload,&payload_size)&&payload_size==sizeof payload);return bad?1:0;}
