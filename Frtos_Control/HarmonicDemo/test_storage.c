#define STORAGE_TEST
#include "storage.c"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    Params p = DEFAULT_PARAMS;
    memset(slots, 0xff, sizeof slots);
    assert(!storage_read(&p));
    assert(!storage_save((Params){0,0,4}));
    assert(!storage_save((Params){31,1,1}));
    assert(!storage_save((Params){10,2,4}));
    assert(!storage_save((Params){10,1,3}));
    assert(storage_save(p) && storage_save(p) && write_count == 1);
    Params changed = {17,1,2};
    for (budget = 0; budget < WORDS; budget++) {
        assert(!storage_save(changed));
        assert(storage_read(&p) && p.limit == 10);
    }
    assert(storage_save(changed));
    assert(storage_read(&p) && p.limit == 17 && p.rate == 2 && p.inject);
    slots[1][2] ^= 1;
    assert(storage_read(&p) && p.limit == 10);
    slots[0][5] ^= 1;
    assert(!storage_read(&p));
    puts("PASS settings");
}
