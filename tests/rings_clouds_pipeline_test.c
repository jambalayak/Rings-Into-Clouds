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
    uint32_t max_down_half=0u, max_clouds_blocks=0u, max_up_half=0u;
    uint32_t total_down=0u, total_up=0u;
    for(uint32_t half=0;half<750u;++half){
        uint32_t input_before=p.input_count, output_before=p.output_count;
        uint32_t blocks_this_half=0u;
        for(uint32_t offset=0;offset<RIC_RINGS_HALF_FRAMES;offset+=RIC_RINGS_DSP_MAX_BLOCK_FRAMES){
            uint32_t n=RIC_RINGS_HALF_FRAMES-offset;
            if(n>RIC_RINGS_DSP_MAX_BLOCK_FRAMES)n=RIC_RINGS_DSP_MAX_BLOCK_FRAMES;
            CHECK(ric_clouds_pipeline_push_rings_block(&p,&rings[offset],n)==0,"Rings chunks <= 24 frames accepted");
        }
        while(p.input_count>=RIC_CLOUDS_BLOCK_FRAMES){
            CHECK(ric_clouds_pipeline_pop_clouds_block(&p,clouds)==0,"complete 32-frame Clouds block available");
            ++blocks_this_half;
            CHECK(ric_clouds_pipeline_push_clouds_block(&p,clouds)==0,"Clouds output block queued");
        }
        uint32_t down_this_half=blocks_this_half*RIC_CLOUDS_BLOCK_FRAMES+p.input_count-input_before;
        uint32_t up_this_half=p.output_count-output_before;
        if(down_this_half>max_down_half)max_down_half=down_this_half;
        if(blocks_this_half>max_clouds_blocks)max_clouds_blocks=blocks_this_half;
        if(up_this_half>max_up_half)max_up_half=up_this_half;
        total_down+=down_this_half; total_up+=up_this_half;
        CHECK(ric_clouds_pipeline_pop_master_half(&p,master)==0,"128-frame master half never underruns");
        CHECK(p.input_count<RIC_CLOUDS_BLOCK_FRAMES,"input FIFO retains only partial block");
        CHECK(p.input_high_water<=RIC_CLOUDS_INPUT_FIFO_CAPACITY,"input FIFO stays bounded");
        CHECK(p.output_high_water<=RIC_CLOUDS_OUTPUT_FIFO_CAPACITY,"output FIFO stays bounded");
    }
    CHECK(p.faults==0u,"no FIFO overrun or underrun");
    CHECK(p.input_high_water<=124u,"input FIFO worst-case occupancy fits 128 frames");
    CHECK(p.output_high_water<=192u,"output FIFO worst-case occupancy fits 256 frames");
    CHECK(p.output_count>=20u && p.output_count<=64u,"primed output queue remains within proven envelope");
    CHECK(max_down_half==93u && max_clouds_blocks==3u && max_up_half==133u,
          "worst half is bounded to 93/3/133 conversion frames and blocks");
    CHECK(total_down==69632u && total_up==96000u,"750-half rational period has exact frame totals");
    CHECK(p.downsampler.phase==0u && p.upsampler.phase==0u,"both rational phases return to zero");
    CHECK(p.input_count==0u && p.output_count==RIC_CLOUDS_PIPELINE_PRIME_FRAMES,
          "FIFOs return to their exact primed state after two periods");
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
