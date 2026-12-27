/* Project's editable modulation settings. Audio receives complete snapshots
 * through the existing mailbox; this data never resides on the audio stack. */
static le_mod_config_t mod_ui FW_POOL;
static unsigned mod_dirty;
static void mod_defaults(le_mod_config_t* m)
{
    memset(m,0,sizeof *m);
    m->attack=100;m->decay=200;m->sustain=32768;m->release=500;
    static const uint32_t rate[4]={25u,50u,100u,200u}; /* centiHz */
    for(unsigned i=0;i<4;i++){
        m->lfo[i].increment=rate[i]*42950u;
        m->lfo[i].depth=32767u;
    }
}
static void mod_flush(void)
{
    if(mod_dirty&&le_mod_publish(&mod_ui))mod_dirty=0;
}
