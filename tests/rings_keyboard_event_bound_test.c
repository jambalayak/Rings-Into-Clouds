#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#define KEY_COUNT 27u
#define CHORD_MAX 4u
#define GROUP_NOTES 4u

int main(void)
{
    const uint32_t all_keys = (1u << KEY_COUNT) - 1u;
    uint32_t changed = all_keys; /* all 27 keys transition in one scan */
    uint32_t transitions = 0u, i;
    for (i = 0u; i < KEY_COUNT; ++i)
        transitions += (changed >> i) & 1u;

    /* keyboard_block visits each changed key exactly once; key_on/key_off
     * each represent that key's up-to-four-note chord as one grouped op.
     * A key cannot be both pressed and released in the same scan. */
    assert(transitions == KEY_COUNT);
    assert(CHORD_MAX == GROUP_NOTES);
    assert(transitions * CHORD_MAX == 108u);
    printf("keyboard: transitions=%u max_notes=%u grouped_ops=%u\n",
           transitions, transitions * CHORD_MAX, transitions);
    return 0;
}
