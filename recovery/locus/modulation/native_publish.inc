/* One producer, one consumer. Validation occurs before publication.
 * Caller retries a busy mailbox; no partial edit is accepted. */
volatile uint8_t le_mod_orbiter_active;
int le_mod_publish(const le_mod_config_t* config) {
  if(!config||config->count>LE_MOD_ROUTES||config->env_mode>RS_ENV_LOOP||rs_mod_pending)return 0;
  for(unsigned i=0;i<4;i++)
    if(config->lfo[i].waveform>RS_LFO_HOLD||config->lfo[i].depth>32767u||config->lfo[i].unipolar>1u)return 0;
  rs_cv_t check;rs_cv_init(&check);
  for(unsigned i=0;i<config->count;i++){
    const le_mod_route_t& r=config->route[i];
    if(!r.amount||!rs_cv_set(&check,r.source,r.destination,r.amount)||check.count!=i+1)return 0;
  }
  rs_mod_mailbox=*config;
  RING_PUBLISH();
  rs_mod_pending=1;
  return 1;
}
void le_mod_keys(unsigned gate,unsigned trigger) {
  uint32_t old=rs_mod_key_event;
  rs_mod_key_event=((old+(trigger?2u:0u))&~1u)|(gate?1u:0u);
}
