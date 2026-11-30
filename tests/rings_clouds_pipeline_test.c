/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded FIFO and 128-frame half scheduling test, with Clouds as a passthrough.
 */
#include <stdint.h>
#include <stdio.h>
#include "rings_clouds_pipeline.h"
#define CHECK(x,label) do { if(!(x)){fprintf(stderr,"FAIL %s line %d\\n",label,__LINE__);return 1;} } while(0)
int main(void) {
    ric_clouds_pipeline_t p;
    ric_clouds_stereo_frame_t rings[RIC_RINGS_HALF_FRAMES];
    ric_clouds_stereo_frame_t clouds[RIC_CLOUDS_BLOCK_FRAMES];
    ric_clouds_stereo_frame_t master[RIC_RINGS_HALF_FRAMES];
    ric_clouds_pipeline_init(&p);
    for(uint32_t i=0;i<RIC_RINGS_HALF_FRAMES;++i){rings[i].left=12000;rings[i].right=-12000;}
    for(uint32_t i=0;i<RIC_CLOUDS_BLOCK_FRAMES;++i){clouds[i].left=0;clouds[i].right=0;}
    for(uint32_t half=0;half<750u;++half){
        for(uint32_t offset=0;offset<RIC_RINGS_HALF_FRAMES;offset+=RIC_RINGS_DSP_MAX_BLOCK_FRAMES){
            uint32_t n=RIC_RINGS_HALF_FRAMES-offset;
            if(n>RIC_RINGS_DSP_MAX_BLOCK_FRAMES)n=RIC_RINGS_DSP_MAX_BLOCK_FRAMES;
            CHECK(ric_clouds_pipeline_push_rings_block(&p,&rings[offset],n)==0,"Rings chunks <= 24 frames accepted");
        }
        while(p.input_count>=RIC_CLOUDS_BLOCK_FRAMES){
            CHECK(ric_clouds_pipeline_pop_clouds_block(&p,clouds)==0,"complete 32-frame Clouds block available");
            CHECK(ric_clouds_pipeline_push_clouds_block(&p,clouds)==0,"Clouds output block queued");
        }
        CHECK(ric_clouds_pipeline_pop_master_half(&p,master)==0,"128-frame master half never underruns");
        CHECK(p.input_count<RIC_CLOUDS_BLOCK_FRAMES,"input FIFO retains only partial block");
        CHECK(p.input_high_water<=RIC_CLOUDS_INPUT_FIFO_CAPACITY,"input FIFO stays bounded");
        CHECK(p.output_high_water<=RIC_CLOUDS_OUTPUT_FIFO_CAPACITY,"output FIFO stays bounded");
    }
    CHECK(p.faults==0u,"no FIFO overrun or underrun");
    CHECK(p.input_high_water<=124u,"input FIFO worst-case occupancy fits 128 frames");
    CHECK(p.output_high_water<=192u,"output FIFO worst-case occupancy fits 256 frames");
    CHECK(p.output_count>=20u && p.output_count<=64u,"primed output queue remains within proven envelope");
    CHECK(p.downsampler.phase==(750u*128u*272u)%375u,"downsample phase after half scheduling");
    ric_clouds_pipeline_init(&p);
    CHECK(ric_clouds_pipeline_pop_master_half(&p,master)<0,"unprimed master underflow is rejected");
    CHECK(p.output_count==RIC_CLOUDS_PIPELINE_PRIME_FRAMES &&
          (p.faults&RIC_CLOUDS_PIPELINE_OUTPUT_UNDERFLOW),"underflow preserves FIFO and latches fault");
    ric_clouds_pipeline_init(&p);
    for(uint32_t i=0;i<300u && !p.faults;++i)
        (void)ric_clouds_pipeline_push_rings_frame(&p,1000,-1000);
    CHECK((p.faults&RIC_CLOUDS_PIPELINE_INPUT_OVERFLOW)!=0u,"input FIFO overflow is detected");
    ric_clouds_pipeline_init(&p);
    for(uint32_t b=0;b<8u && !p.faults;++b)
        (void)ric_clouds_pipeline_push_clouds_block(&p,clouds);
    CHECK((p.faults&RIC_CLOUDS_PIPELINE_OUTPUT_OVERFLOW)!=0u,"output FIFO overflow is detected");
    puts("PASS: Rings 24-frame chunks, Clouds 32-frame blocks, 128-frame halves, bounded stereo FIFOs");
    return 0;
}
