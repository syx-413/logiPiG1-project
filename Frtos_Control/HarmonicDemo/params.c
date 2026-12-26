#include "params.h"
#include "BSP.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"
#include <string.h>
#ifdef FPGA_WAVE
#include "fpga.h"
#endif

#ifdef FPGA_WAVE
static bool boot_pending;
static TickType_t retry_at;
#endif

static const char *load_settings(Params *p)
{
#ifdef FPGA_WAVE
    return fpga_load(p);
#else
    *p = DEFAULT_PARAMS;
    return storage_read(p) ? "LOADED" : "DEFAULT";
#endif
}

// One request at a time. Only the demo task touches Flash.
static char line[24];
static volatile bool pending;

void USART0_IRQHandler(void)
{
    static unsigned n;
    uint32_t flags = USART_STAT0(USART0);
    char c = (char)USART_DATA(USART0);
    if (pending) return;
    if (flags & (USART_STAT0_ORERR | USART_STAT0_FERR | USART_STAT0_NERR | USART_STAT0_PERR)) {
        n = 0;
        return;
    }
    if (c == '@') n = 0;
    else if (!n) return;
    if (c == '\n') {
        line[n] = 0;
        n = 0;
        __DMB();
        pending = true;
    } else if (n < sizeof line - 1 && c >= 32 && c <= 126) line[n++] = c;
    else n = 0;
}

void params_show(const Params *p, const char *result)
{
    LOG_INFO("CFG %s %02u %u %u", result, p->limit, p->inject, p->rate);
}

void params_start(Params *p)
{
#ifndef LOG_BACKEND_UART
    /* RTT 模式下，参数接收仍需独立初始化 USART0。 */
    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_USART0);
    usart_deinit(USART0);
    usart_baudrate_set(USART0, 115200U);
#endif
    gpio_init(BSP_DAP_PORT, GPIO_MODE_IPU, GPIO_OSPEED_50MHZ, BSP_DAP_RX_PIN);
    usart_receive_config(USART0, USART_RECEIVE_ENABLE);
    usart_enable(USART0);
    usart_interrupt_enable(USART0, USART_INT_RBNE);
    nvic_irq_enable(USART0_IRQn, 6, 0);
    *p = DEFAULT_PARAMS;
    const char *result = load_settings(p);
#ifdef FPGA_WAVE
    // The MCU can start before the FPGA finishes configuration.
    boot_pending = !strcmp(result, "NOFPGA");
    retry_at = xTaskGetTickCount();
#endif
    params_show(p, result);
}

bool params_poll(Params *p)
{
#ifdef FPGA_WAVE
    if (!pending && boot_pending && xTaskGetTickCount()-retry_at >= pdMS_TO_TICKS(1000)) {
        const char *result = load_settings(p);
        retry_at = xTaskGetTickCount();
        if (strcmp(result, "NOFPGA")) {
            boot_pending = false;
            params_show(p, result);
        }
        return true;
    }
#endif
    if (!pending) return false;
    char cmd[sizeof line];
    taskENTER_CRITICAL();
    memcpy(cmd, line, sizeof line);
    pending = false;
    taskEXIT_CRITICAL();
    const char *reply = "ERROR";
    if (!strcmp(cmd, "@GET")) reply = "CURRENT";
    else if (!strcmp(cmd, "@LOAD")) {
        reply = load_settings(p);
    } else if (strlen(cmd) == 9 && (!memcmp(cmd, "@SET ", 5) || !memcmp(cmd, "@SAV ", 5))
               && strspn(cmd+5, "0123456789") == 4) {
        Params next = {(cmd[5]-'0')*10 + cmd[6]-'0', cmd[7]-'0', cmd[8]-'0'};
        bool save = !memcmp(cmd, "@SAV ", 5);
        if (params_valid(next)) {
            if (!save) {
                *p = next;
                reply = "APPLIED";
            } else {
#ifdef FPGA_WAVE
                reply = fpga_save(next);
                if (!strcmp(reply, "EXTSAVED")) *p = next;
#else
                if (storage_save(next)) {
                    *p = next;
                    reply = "SAVED";
                }
#endif
            }
        }
    }
#ifdef FPGA_WAVE
    if (!strcmp(reply, "EXTSAVED") || !strcmp(reply, "EXTLOAD") ||
        !strcmp(reply, "DEFAULT") || !strcmp(reply, "LEGACY")) boot_pending = false;
#endif
    params_show(p, reply);
    return true;
}
