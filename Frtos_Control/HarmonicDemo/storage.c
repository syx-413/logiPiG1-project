#include "params.h"
#include <string.h>
#ifndef STORAGE_TEST
#include "gd32f30x.h"
#endif

// Separate erase units. The previously committed record stays untouched.
enum { MAGIC = 0x48354301, WORDS = 6 };
#ifndef STORAGE_TEST
static volatile const uint32_t *const slots[] = {
    (const uint32_t *)0x0801F000, (const uint32_t *)0x0801F800
};

static bool replace(unsigned slot, const uint32_t *data)
{
    const uint32_t addr = (uint32_t)slots[slot];
    fmc_bank0_unlock();
    fmc_flag_clear(FMC_FLAG_BANK0_END);
    fmc_flag_clear(FMC_FLAG_BANK0_PGERR);
    fmc_flag_clear(FMC_FLAG_BANK0_WPERR);
    bool ok = fmc_page_erase(addr) == FMC_READY;
    for (unsigned i = 0; ok && i < WORDS; i++)
        ok = fmc_word_program(addr + 4*i, data[i]) == FMC_READY;
    fmc_bank0_lock();
    return ok;
}
#else
static uint32_t slots[2][WORDS];
static unsigned write_count, budget = WORDS;
static bool replace(unsigned slot, const uint32_t *data)
{
    write_count++;
    memset(slots[slot], 0xff, sizeof slots[slot]);
    memcpy(slots[slot], data, budget * sizeof *data);
    return budget == WORDS;
}
#endif

bool params_valid(Params p)
{
    return p.limit >= 1 && p.limit <= 30 && p.inject <= 1 &&
           (p.rate == 1 || p.rate == 2 || p.rate == 4);
}

static uint32_t crc(const uint32_t *words)
{
    uint32_t value = UINT32_MAX;
    for (unsigned i = 0; i < WORDS-1; i++) {
        value ^= words[i];
        for (unsigned j = 0; j < 32; j++)
            value = (value >> 1) ^ ((value & 1) ? 0xedb88320u : 0u);
    }
    return ~value;
}

static int latest(Params *out, uint32_t *sequence)
{
    int chosen = -1;
    for (int i = 0; i < 2; i++) {
        uint32_t data[WORDS];
        for (unsigned j = 0; j < WORDS; j++) data[j] = slots[i][j];
        Params p = {data[2], data[3], data[4]};
        if (data[0] != MAGIC || data[5] != crc(data) || !params_valid(p)) continue;
        if (chosen < 0 || (int32_t)(data[1] - *sequence) > 0) {
            chosen = i;
            *sequence = data[1];
            *out = p;
        }
    }
    return chosen;
}

bool storage_read(Params *out)
{
    uint32_t seq = 0;
    return latest(out, &seq) >= 0;
}

bool storage_save(Params p)
{
    if (!params_valid(p)) return false;
    Params old;
    uint32_t seq = 0;
    int active = latest(&old, &seq);
    if (active >= 0 && p.limit == old.limit && p.inject == old.inject && p.rate == old.rate)
        return true;
    unsigned dest = active == 0 ? 1 : 0;
    // Do not erase an unknown record left by another application.
    if (slots[dest][0] != UINT32_MAX && slots[dest][0] != MAGIC) return false;
    uint32_t data[WORDS] = {MAGIC, seq+1, p.limit, p.inject, p.rate};
    data[5] = crc(data);
    if (!replace(dest, data)) return false;
    for (unsigned i = 0; i < WORDS; ++i)
        if (slots[dest][i] != data[i]) return false;
    return true;
}
