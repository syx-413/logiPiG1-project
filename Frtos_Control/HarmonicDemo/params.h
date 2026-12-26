#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    unsigned limit, inject, rate;
} Params;

#define DEFAULT_PARAMS ((Params){10, 0, 4})
bool params_valid(Params p);
bool storage_read(Params *out);
bool storage_save(Params p);
void params_start(Params *p);
bool params_poll(Params *p);
void params_show(const Params *p, const char *result);
