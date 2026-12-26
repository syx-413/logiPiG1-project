#include "BSP.h"
#include "gd32f30x_misc.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"
#include "meter.h"
#include "params.h"
#ifdef FPGA_WAVE
#include "fpga.h"
#define SOURCE "FPGA"
#define ID_SUFFIX fpga_id_suffix()
#else
#define SOURCE "SIM"
#define ID_SUFFIX ""
#endif

static void report(Params p)
{
    bool distorted = p.inject;
    static float samples[POINTS];
#ifdef FPGA_WAVE
    if (!fpga_read(samples, distorted)) {
        bsp_led_off(LED_GREEN | LED_RED);
        LOG_WARN("FPGA frame unavailable");
        return;
    }
#else
    simulate(samples, distorted ? 20 : 0);
#endif
    Reading r = measure(samples);
    if (r.fundamental < 1.0f) {
        LOG_WARN("Invalid fundamental");
        return;
    }
    unsigned rms = (unsigned)(r.rms * 100 + 0.5f);
    // 模拟源始终有峰值 100 的基波。用整数输出以兼容 nano printf。
    unsigned ratio = (unsigned)(1000 * r.fifth / r.fundamental + 0.5f);
    bool alarm = ratio >= p.limit * 10;
    bsp_led_off(LED_GREEN | LED_RED);
    bsp_led_on(alarm ? LED_RED : LED_GREEN);
    LOG_INFO(SOURCE " RMS=%u.%02u H1=%u H5=%u H5/H1=%u.%u%% %s%s",
             rms/100, rms%100, (unsigned)(r.fundamental+0.5f),
             (unsigned)(r.fifth+0.5f), ratio/10, ratio%10, alarm ? "HIGH" : "OK", ID_SUFFIX);
}

static void demo(void *arg)
{
    (void)arg;
    bool pressed = false;
    Params p;
#ifdef FPGA_WAVE
    fpga_init();
#endif
    params_start(&p);
    unsigned count = 0, ticks = 0;
    TickType_t last = xTaskGetTickCount();
#ifdef FPGA_WAVE
    fpga_set_mode(p.inject);
#else
    report(p);
#endif
    for (;;) {
        xTaskDelayUntil(&last, pdMS_TO_TICKS(10));
        if (params_poll(&p)) {
            last = xTaskGetTickCount();
#ifdef FPGA_WAVE
            fpga_set_mode(p.inject);
#endif
            ticks = 0;
        }
        if (bsp_key_pressed() == pressed) {
            count = 0;
        } else if (++count == 3) {
            count = 0;
            pressed = !pressed;
            if (pressed) {
                p.inject ^= 1;
                params_show(&p, "KEY");
#ifdef FPGA_WAVE
                fpga_set_mode(p.inject);
#endif
                ticks = 0;
            }
        }
        if (++ticks >= 100 / p.rate) {
            ticks = 0;
            report(p);
        }
    }
}

static void halt(void)
{
    taskDISABLE_INTERRUPTS();
    for (;;) {}
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    halt();
}

void vApplicationMallocFailedHook(void) { halt(); }

int main(void)
{
    nvic_priority_group_set(NVIC_PRIGROUP_PRE4_SUB0);
    SystemCoreClockUpdate();
    bsp_led_init(LED_GREEN | LED_RED);
    bsp_key_init();
    if (log_init() && xTaskCreate(demo, "harmonic", 640, NULL, 2, NULL) == pdPASS)
        vTaskStartScheduler();
    halt();
}
