#include <stdint.h>
#include <stddef.h>
#include "game_logic.h"


#define NAME_SYLLABLES 16

static const char name_table[NAME_SYLLABLES][3] = {
    "he", "lo", "sa", "me",
    "ni", "ra", "du", "so",
    "re", "va", "we", "ze",
    "co", "li", "ho", "ba"
};

static uint32_t rng_next(uint32_t *s)   /* xorshift32 */
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

void gl_name_generate(uint32_t *rng_state, char out[NAME_LEN + 1])
// collecting random name
{
    // random from 4 bln
    uint32_t v = rng_next(rng_state);

    // rng_next returned v = 0x...742 (we need last 4 digits in bits: 0111 0100 0010).

    // NAME_LEN = 6 (еще +1 для коечного символа)
    for (int i = 0; i < NAME_LEN / 2; i++) {
        // loop 0, 1, 2


        uint8_t idx = (v >> (i * 4)) & 0x0F;   /* 16 слогов = 4 бита */
        // taking last 4 bits


        out[i * 2]     = name_table[idx][0];
        out[i * 2 + 1] = name_table[idx][1];
    }
    out[NAME_LEN] = '\0';
}