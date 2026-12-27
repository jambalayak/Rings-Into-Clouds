/* Shared modulation settings mailbox. Main/UI producer, audio-tick consumer.
 * All values are fixed-point control units, never sample-loop state.
 * Patch editing/preset serialization will use this API in a later stage. */
#define LE_MOD_ROUTES 24
typedef struct {
    uint32_t increment, offset;
    uint16_t depth;
    uint8_t waveform, unipolar;
} le_mod_lfo_t;
typedef struct {
    uint8_t source, destination;
    int8_t amount;
} le_mod_route_t;
typedef struct {
    le_mod_lfo_t lfo[4];
    uint16_t attack, decay, sustain, release;
    uint8_t env_mode, count;
    le_mod_route_t route[LE_MOD_ROUTES];
} le_mod_config_t;
int le_mod_publish(const le_mod_config_t* config);
void le_mod_keys(unsigned gate, unsigned trigger);
extern volatile uint8_t le_mod_orbiter_active;
