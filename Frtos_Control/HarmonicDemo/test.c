#include "meter.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    float x[POINTS];
    for (int h = 0; h <= 20; h += 10) {
        simulate(x, h);
        Reading r = measure(x);
        printf("RMS=%.2f H1=%.2f H5=%.2f\n", r.rms, r.fundamental, r.fifth);
        assert(fabsf(r.rms - sqrtf((10000 + h*h)/2.f)) < 0.001f);
        assert(fabsf(r.fundamental - 100) < 0.001f);
        assert(fabsf(r.fifth - h) < 0.001f);
    }
    for (int i = 0; i < POINTS; i++) {
        double a = 6.28318530718 * i / POINTS;
        x[i] = 9*cos(a) + 3*cos(5*a + 0.7) + 4*sin(7*a);
    }
    Reading r = measure(x);
    assert(fabsf(r.fifth - 3) < 0.001f && fabsf(r.fundamental - 9) < 0.001f);
}
