/*
 * Test-only fragment included inside job_song(), immediately before the
 * normal transport start. The fork keeps the golden master render untouched:
 * the child replays the same fixture, optionally removes Track 2 step events,
 * and hashes each retained part's raw track_render() output before track FX.
 *
 * The block order mirrors mix_block()/mix_part(): events_block, perf_begin,
 * mod_begin, T_SPREAD, track_render, mod_end, then track_lfo_end.
 */
if (getenv("SONG_PROOF_PRE_FX")) {
    pid_t proof_pid;
    int proof_status = 0;

    fflush(stdout);
    proof_pid = fork();
    if (proof_pid < 0) {
        perror("SONG_PROOF_PRE_FX fork");
        exit(2);
    }
    if (proof_pid == 0) {
        uint64_t proof_hash[NPART];
        uint32_t proof_p, proof_i, proof_byte;
        uint32_t proof_tail_end;
        int32_t proof_out[CTL];
        const char *proof_remove_track2 = getenv("SONG_PROOF_REMOVE_TRACK2");

        for (proof_p = 0; proof_p < NPART; proof_p++)
            proof_hash[proof_p] = 14695981039346656037ull;

        /* Only the pre-FX child is isolated. The parent retains the real song. */
        if (proof_remove_track2 && proof_remove_track2[0] == '1')
            memset(t2->step, 0, sizeof t2->step);

#if FELUCCA_CPU2
#define RIC_PROOF_LFO_END() do { \
    for (proof_p = 0; proof_p < NPART; proof_p++) \
        track_lfo_end(&trk[proof_p]); \
} while (0)
#else
#define RIC_PROOF_LFO_END() do { } while (0)
#endif

#define RIC_PROOF_BLOCK() do { \
    events_block(CTL); \
    (void)perf_begin(CTL); \
    for (proof_p = 0; proof_p < NPART; proof_p++) { \
        track_t *proof_track = &trk[proof_p]; \
        memset(proof_out, 0, sizeof proof_out); \
        mod_begin(proof_track); \
        T_SPREAD(proof_track) = proof_track->p[P_SPRD] > 0 && \
            (trk_vmode(proof_track) == V_POLY || trk_vmode(proof_track) == V_UNISON); \
        (void)track_render(proof_track, proof_out, CTL); \
        if (proof_p == 0 || proof_p == 2 || proof_p == 3) { \
            for (proof_i = 0; proof_i < CTL; proof_i++) { \
                uint32_t proof_sample = (uint32_t)proof_out[proof_i]; \
                for (proof_byte = 0; proof_byte < 4; proof_byte++) { \
                    proof_hash[proof_p] ^= (uint8_t)(proof_sample >> (8u * proof_byte)); \
                    proof_hash[proof_p] *= 0x100000001B3ull; \
                } \
            } \
        } \
        if (MOD(proof_track).on) \
            mod_end(proof_track); \
    } \
    RIC_PROOF_LFO_END(); \
    fpos += CTL; \
} while (0)

        /* Same block count as run_to(8u * FS). */
        transport_req = 1;
        while (fpos < 8u * FS)
            RIC_PROOF_BLOCK();

        /* Same stop block, voice-free wait, and post-voice tail as finish(). */
        transport_req = 2;
        RIC_PROOF_BLOCK();
        rel_at = fpos;
        dc_end = fpos;
        while (!parts_free() && fpos < rel_at + FREE_CAP_S * FS)
            RIC_PROOF_BLOCK();

        if (!parts_free()) {
            fprintf(stderr, "SONG_PROOF_PRE_FX: voices did not become free\n");
            fflush(stderr);
            _exit(2);
        }

        proof_tail_end = fpos + TAIL_S * FS;
        while (fpos < proof_tail_end)
            RIC_PROOF_BLOCK();

#undef RIC_PROOF_BLOCK
#undef RIC_PROOF_LFO_END

        printf("SONG_PROOF_TRACK_1_PRE_FX=%016llx\n",
               (unsigned long long)proof_hash[0]);
        printf("SONG_PROOF_TRACK_3_PRE_FX=%016llx\n",
               (unsigned long long)proof_hash[2]);
        printf("SONG_PROOF_TRACK_4_PRE_FX=%016llx\n",
               (unsigned long long)proof_hash[3]);
        fflush(stdout);
        _exit(0);
    }

    if (waitpid(proof_pid, &proof_status, 0) != proof_pid ||
        !WIFEXITED(proof_status) || WEXITSTATUS(proof_status) != 0) {
        fprintf(stderr, "SONG_PROOF_PRE_FX child failed\n");
        exit(2);
    }
}
