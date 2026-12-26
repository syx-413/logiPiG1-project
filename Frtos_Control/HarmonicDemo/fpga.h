#pragma once
#include "params.h"
const char *fpga_load(Params *p);
const char *fpga_save(Params p);
void fpga_init(void);
void fpga_set_mode(bool high);
bool fpga_read(float *samples, bool high);
const char *fpga_id_suffix(void);
