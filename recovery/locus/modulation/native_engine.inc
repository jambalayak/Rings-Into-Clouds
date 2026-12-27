/* Primary audio core owns all active runtime state. UI publishes one complete
 * validated configuration, never mutates it while audio consumes it. */
static le_mod_config_t rs_mod_mailbox;
static volatile uint8_t rs_mod_pending;
static volatile uint32_t rs_mod_key_event;
static uint32_t rs_mod_key_seen;
static rs_lfo_t rs_mod_lfo[RS_LFO_COUNT];
static rs_lfo_config_t rs_mod_lfo_cfg[RS_LFO_COUNT];
static rs_env_t rs_mod_env;
static rs_env_config_t rs_mod_env_cfg;
static rs_cv_t rs_mod_routes;
static int32_t rs_mod_sum[RS_CV_DESTINATIONS];
static_assert(LE_MOD_ROUTES==RS_CV_CAPACITY,"route limit mismatch");
static_assert(RS_CV_FM_VOICE==3,"FM Voice mapping must match LP_RES_MODEL");

static void rs_mod_init() {
  rs_mod_pending=0;rs_mod_key_event=rs_mod_key_seen=0;
  rs_lfo_bank_init(rs_mod_lfo,0x52534d4fu);
  rs_env_reset(&rs_mod_env);rs_cv_init(&rs_mod_routes);
  le_mod_orbiter_active=0;
  for(unsigned i=0;i<RS_CV_DESTINATIONS;i++)rs_mod_sum[i]=0;
}
static void rs_mod_consume() {
  if(!rs_mod_pending)return;
  RING_PUBLISH();
  const le_mod_config_t& c=rs_mod_mailbox;
  for(unsigned i=0;i<RS_LFO_COUNT;i++)
    rs_mod_lfo_cfg[i]={c.lfo[i].increment,c.lfo[i].offset,c.lfo[i].depth,
                      c.lfo[i].waveform,c.lfo[i].unipolar};
  rs_mod_env_cfg={c.attack,c.decay,c.sustain,c.release,c.env_mode};
  rs_cv_init(&rs_mod_routes);
  unsigned orb=0;
  for(unsigned i=0;i<c.count;i++){
    const le_mod_route_t& r=c.route[i];
    rs_cv_set(&rs_mod_routes,r.source,r.destination,r.amount);
    if(r.source<=RS_CV_Y)orb=1;
  }
  le_mod_orbiter_active=(uint8_t)orb;
  if(!rs_mod_routes.count){
    rs_env_reset(&rs_mod_env);
    for(unsigned i=0;i<RS_CV_DESTINATIONS;i++)rs_mod_sum[i]=0;
  }
  RING_PUBLISH();
  rs_mod_pending=0;
}
static void rs_mod_tick(unsigned model) {
  rs_mod_consume();
  if(!rs_mod_routes.count) {
    /* No routes: leave the baseline parameter path completely untouched.
     * Hold generators in the initial off state until first patch. */
    rs_mod_key_seen=rs_mod_key_event;
    return;
  }
  int16_t sources[RS_CV_SOURCES];
  for(unsigned i=0;i<4;i++)sources[i]=(int16_t)(((int32_t)orb_view.x[i]-64)*512);
  rs_lfo_bank_tick(rs_mod_lfo,rs_mod_lfo_cfg,0,&sources[RS_CV_LFO1]);
  uint32_t keys=rs_mod_key_event;
  unsigned trigger=(keys>>1)!=(rs_mod_key_seen>>1);
  rs_mod_key_seen=keys;
  sources[RS_CV_ENV]=(int16_t)(rs_env_tick(&rs_mod_env,&rs_mod_env_cfg,keys&1u,trigger)>>1);
  rs_cv_sum(&rs_mod_routes,sources,model,rs_mod_sum);
}
static float rs_mod_param(unsigned lp,unsigned destination) {
  int32_t sum=rs_mod_sum[destination];
  if(!sum)return sm[lp];
  return (float)rs_cv_effective(destination,(int32_t)sm[lp],sum);
}
