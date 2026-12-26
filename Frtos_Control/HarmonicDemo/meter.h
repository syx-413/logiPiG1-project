#pragma once

enum { POINTS = 128 };
typedef struct {
    float rms, fundamental, fifth;
} Reading;

void simulate(float samples[POINTS], float fifth_peak);
Reading measure(const float samples[POINTS]);
