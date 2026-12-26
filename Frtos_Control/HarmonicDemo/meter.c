#include "meter.h"
#include <math.h>

static const float step = 6.28318530718f / POINTS;

void simulate(float samples[POINTS], float fifth_peak)
{
    for (unsigned i = 0; i < POINTS; i++) {
        float angle = step * i;
        samples[i] = 100.0f * sinf(angle) + fifth_peak * sinf(5 * angle);
    }
}

// 整周期单频 DFT，正交投影同时保留任意初相下的幅值。
static float peak(const float *samples, unsigned harmonic)
{
    float re = 0, im = 0;
    for (unsigned i = 0; i < POINTS; i++) {
        float angle = step * (harmonic * i);
        re += samples[i] * cosf(angle);
        im -= samples[i] * sinf(angle);
    }
    return (2.0f / POINTS) * sqrtf(re * re + im * im);
}

Reading measure(const float samples[POINTS])
{
    float sum = 0;
    for (unsigned i = 0; i < POINTS; i++)
        sum += samples[i] * samples[i];
    return (Reading){sqrtf(sum / POINTS), peak(samples, 1), peak(samples, 5)};
}
