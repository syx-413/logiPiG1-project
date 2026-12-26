
#include "log.h"
#include "BSP.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>

#ifdef LOG_BACKEND_RTT
#include "SEGGER_RTT.h"
#endif

#if !defined(LOG_BACKEND_UART) && !defined(LOG_BACKEND_RTT)
#error "At least one logging backend must be enabled"
#endif

/* ==================== 日志配置 ==================== */

typedef struct {
    char text[128];
    uint16_t size;
} log_line_t;

#ifdef LOG_ENABLE_DEBUG
#define LOG_QUEUE_DEPTH 16U
#else
#define LOG_QUEUE_DEPTH 8U
#endif

#define LOG_TASK_STACK_WORDS 256U
#define LOG_TASK_PRIORITY    1U

/* ==================== 全局变量 ==================== */

static QueueHandle_t lines;

static volatile uint32_t dropped;

#ifdef LOG_BACKEND_UART

static TaskHandle_t sender;
static volatile uint32_t dma_errors;

#ifdef LOG_ENABLE_DEBUG
static volatile uint32_t dma_done;
static volatile uint32_t tx_bytes;
#endif

#endif

#ifdef LOG_BACKEND_RTT

static volatile uint32_t rtt_dropped;
static volatile uint32_t rtt_bytes;

#endif

/* ==================== 日志写入 ==================== */

void log_write(const char *level, const char *fmt, ...)
{
    if (lines == NULL) {
        return;
    }

    log_line_t line;

    uint32_t ms = (uint32_t)(
        (uint64_t)xTaskGetTickCount() * 1000U /
        configTICK_RATE_HZ
    );

    /* 预留 CR、LF 两个字节 */
    const size_t capacity = sizeof(line.text) - 2U;

    int prefix = snprintf(
        line.text,
        capacity,
        "[%06lu ms] [%-5s] [%s] ",
        (unsigned long)ms,
        level,
        pcTaskGetName(NULL)
    );

    if (prefix < 0 || (size_t)prefix >= capacity) {
        return;
    }

    va_list args;

    va_start(args, fmt);

    int n = vsnprintf(
        line.text + prefix,
        capacity - prefix,
        fmt,
        args
    );

    va_end(args);

    if (n < 0) {
        return;
    }

    size_t len = (size_t)prefix + (size_t)n;

    if (len >= capacity) {

        len = capacity - 1U;

        /* 避免截断 UTF-8 多字节字符 */
        size_t start = len - 1U;

        while (start > 0U &&
               ((unsigned char)line.text[start] & 0xc0U)
                   == 0x80U) {
            --start;
        }

        unsigned char lead =
            (unsigned char)line.text[start];

        size_t width =
            lead >= 0xf0U ? 4U :
            lead >= 0xe0U ? 3U :
            lead >= 0xc0U ? 2U : 1U;

        if (len - start < width) {
            len = start;
        }
    }

    line.text[len++] = '\r';
    line.text[len++] = '\n';

    line.size = (uint16_t)len;

    /* 非阻塞提交，队列满时丢弃新日志 */
    if (xQueueSend(lines, &line, 0) != pdPASS) {

        taskENTER_CRITICAL();
        ++dropped;
        taskEXIT_CRITICAL();
    }
}

/* ==================== 日志状态统计 ==================== */

#ifdef LOG_ENABLE_DEBUG

void log_report_status(void)
{
    if (lines == NULL) {
        return;
    }

    unsigned waiting =
        (unsigned)uxQueueMessagesWaiting(lines);

    LOG_DEBUG(
        "LOG | queue=%u/%u (%u%%) dropped=%lu",
        waiting,
        LOG_QUEUE_DEPTH,
        waiting * 100U / LOG_QUEUE_DEPTH,
        (unsigned long)dropped
    );

#ifdef LOG_BACKEND_UART

    LOG_DEBUG(
        "UART | DMA errors=%lu done=%lu bytes=%lu",
        (unsigned long)dma_errors,
        (unsigned long)dma_done,
        (unsigned long)tx_bytes
    );

#endif

#ifdef LOG_BACKEND_RTT

    LOG_DEBUG(
        "RTT | bytes=%lu dropped=%lu",
        (unsigned long)rtt_bytes,
        (unsigned long)rtt_dropped
    );

#endif
}

#endif

/* ==================== 日志发送任务 ==================== */

static void log_task(void *arg)
{
    (void)arg;

    log_line_t line;

    for (;;) {

        if (xQueueReceive(
                lines,
                &line,
                portMAX_DELAY) != pdPASS) {
            continue;
        }

        /* ---------- RTT 输出 ---------- */

#ifdef LOG_BACKEND_RTT

        unsigned written = SEGGER_RTT_Write(
            0,
            line.text,
            line.size
        );

        rtt_bytes += written;

        if (written != line.size) {
            ++rtt_dropped;
        }

#endif

        /* ---------- UART DMA 输出 ---------- */

#ifdef LOG_BACKEND_UART

#ifdef LOG_ENABLE_DEBUG
        tx_bytes += line.size;
#endif

        bsp_log_uart_send(
            line.text,
            line.size
        );

        /*
         * DMA 传输期间不能覆盖 line。
         * 等待 DMA 中断通知后再接收下一条日志。
         */
        ulTaskNotifyTake(
            pdTRUE,
            portMAX_DELAY
        );

#endif
    }
}

/* ==================== UART DMA 中断 ==================== */

#ifdef LOG_BACKEND_UART

void DMA0_Channel3_IRQHandler(void)
{
    if (dma_flag_get(
            DMA0,
            DMA_CH3,
            DMA_FLAG_ERR)) {

        ++dma_errors;

    } else if (!dma_flag_get(
                   DMA0,
                   DMA_CH3,
                   DMA_FLAG_FTF)) {

        return;

#ifdef LOG_ENABLE_DEBUG

    } else {

        ++dma_done;

#endif
    }

    dma_channel_disable(
        DMA0,
        DMA_CH3
    );

    dma_flag_clear(
        DMA0,
        DMA_CH3,
        DMA_FLAG_G
    );

    BaseType_t wake = pdFALSE;

    vTaskNotifyGiveFromISR(
        sender,
        &wake
    );

    portYIELD_FROM_ISR(wake);
}

#endif

/* ==================== 日志初始化 ==================== */

bool log_init(void)
{
    if (lines != NULL) {
        return true;
    }

#ifdef LOG_BACKEND_RTT
    /* 通道 0 的非阻塞模式由 SEGGER_RTT_Conf.h 设置。 */
    SEGGER_RTT_Init();
#endif

    lines = xQueueCreate(
        LOG_QUEUE_DEPTH,
        sizeof(log_line_t)
    );

    if (lines == NULL) {
        return false;
    }

    if (xTaskCreate(
            log_task,
            "log",
            LOG_TASK_STACK_WORDS,
            NULL,
            LOG_TASK_PRIORITY,

#ifdef LOG_BACKEND_UART
            &sender
#else
            NULL
#endif

        ) != pdPASS) {

        vQueueDelete(lines);
        lines = NULL;

        return false;
    }

#ifdef LOG_BACKEND_UART

    bsp_log_uart_init();

#endif

    return true;
}
