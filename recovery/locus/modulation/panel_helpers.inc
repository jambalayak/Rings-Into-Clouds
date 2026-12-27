/* Current selection is panel-only. Config and routes are project data. */
static uint8_t mod_src,mod_module,mod_dest,mod_full;
static const char* const mod_res_dest[]={"TUNE","STRUCT","BRIGHT","DAMP","POS"};
static const char* const mod_sky_dest[]={"POS","SIZE","PITCH","DENS","TEX","BLEND","SPREAD","FEEDBK"};
static unsigned mod_lfo_index(void){return (unsigned)(page-P_LFO1);}
static unsigned mod_dst_id(void){return mod_module?5u+mod_dest:mod_dest;}
static int mod_route_amount(void)
{
    for(unsigned i=0;i<mod_ui.count;i++)if(mod_ui.route[i].source==mod_src&&mod_ui.route[i].destination==mod_dst_id())return mod_ui.route[i].amount;
    return 0;
}
static void mod_route_edit(int v)
{
    mod_full=0;
    for(unsigned i=0;i<mod_ui.count;i++)if(mod_ui.route[i].source==mod_src&&mod_ui.route[i].destination==mod_dst_id()){
        if(v)mod_ui.route[i].amount=(int8_t)v;
        else {
            for(unsigned j=i+1;j<mod_ui.count;j++)mod_ui.route[j-1]=mod_ui.route[j];
            mod_ui.route[--mod_ui.count]=(le_mod_route_t){0};
        }
        mod_dirty=1;return;
    }
    if(!v)return;
    if(mod_ui.count>=LE_MOD_ROUTES){mod_full=1;return;}
    mod_ui.route[mod_ui.count++]=(le_mod_route_t){mod_src,(uint8_t)mod_dst_id(),(int8_t)v};
    mod_dirty=1;
}
