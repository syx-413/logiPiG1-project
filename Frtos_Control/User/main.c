#include "BSP.h"
#include "gd32f30x_misc.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"

/* 栈深度以 32 位字为单位。Debug 的 LED 任务不格式化日志。 */
#ifdef LOG_ENABLE_DEBUG
#define LED_STACK_WORDS 160U
#define MONITOR_STACK_WORDS 448U
#else
#define LED_STACK_WORDS 512U
#endif

static volatile unsigned toggles;

static void led_task(void *pv)
{
    (void)pv;
#ifndef LOG_ENABLE_DEBUG
    LOG_INFO("FreeRTOS started, CPU=%lu Hz", (unsigned long)SystemCoreClock);
#endif
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        bsp_led_toggle(LED_RED);
        ++toggles;
#ifndef LOG_ENABLE_DEBUG
        if (toggles % 20U == 0U) {
            LOG_INFO("Running, LED toggles=%u", toggles);
        }
#endif
        /* 按固定时间点唤醒，减少任务执行时间带来的累计偏差。 */
        xTaskDelayUntil(&last, pdMS_TO_TICKS(500));
    }
}

#ifdef LOG_ENABLE_DEBUG
#include "task_stats.h"
#define REPORT_MS 5000U
#define KEY_SAMPLE_MS 10U

/* 链接脚本定义的地址符号。Flash 包括 .data 的初始化副本，
 * RAM 包括静态变量、FreeRTOS 堆、C 库堆和主栈预留，不能再加一遍任务栈。 */
static void report_board(void)
{
    extern unsigned char _sidata[], _sdata[], _edata[], _sp[];
    unsigned flash = (uintptr_t)_sidata - 0x08000000U + ((uintptr_t)_edata - (uintptr_t)_sdata);
    unsigned ram = (uintptr_t)_sp - 0x20000000U;
    unsigned fp = flash * 10000U / (128U * 1024U);
    unsigned rp = ram * 10000U / (32U * 1024U);
    LOG_INFO("GD32F303CBT6 Cortex-M4F | FreeRTOS %s | DEBUG | GCC %s",
             tskKERNEL_VERSION_NUMBER, __VERSION__);
    LOG_INFO("Clock MHz | SYS=%lu AHB=%lu APB1=%lu APB2=%lu",
             (unsigned long)rcu_clock_freq_get(CK_SYS) / 1000000UL,
             (unsigned long)rcu_clock_freq_get(CK_AHB) / 1000000UL,
             (unsigned long)rcu_clock_freq_get(CK_APB1) / 1000000UL,
             (unsigned long)rcu_clock_freq_get(CK_APB2) / 1000000UL);
    LOG_INFO("Flash image=%u/131072 B (%u.%02u%%) | RAM reserved=%u/32768 B (%u.%02u%%)",
             flash, fp / 100U, fp % 100U, ram, rp / 100U, rp % 100U);
    LOG_INFO("RTOS | tick=%u Hz SysTick LOAD=%lu priorities=0..%u preemption=%u",
             (unsigned)configTICK_RATE_HZ, (unsigned long)SysTick->LOAD,
             (unsigned)configMAX_PRIORITIES - 1U, (unsigned)configUSE_PREEMPTION);
#ifdef LOG_BACKEND_RTT
    LOG_INFO("SEGGER RTT | channel 0 | non-blocking");
#endif
#ifdef LOG_BACKEND_UART
    LOG_INFO("DAPLink | USART0 PA9 TX 115200 8N1 | DMA0 CH3 IRQ priority=%u",
             (unsigned)NVIC_GetPriority(DMA0_Channel3_IRQn));
#endif
    LOG_INFO("DWT CPU sample=%u ms | PB7 toggles every 500 ms | Try SW1 (PA8, active low)",
             REPORT_MS);
}

static void report_status(bool pressed)
{
    unsigned count = toggles;
    unsigned free_bytes = (unsigned)xPortGetFreeHeapSize();
    unsigned used = (unsigned)configTOTAL_HEAP_SIZE - free_bytes;
    unsigned pct = used * 10000U / (unsigned)configTOTAL_HEAP_SIZE;
    LOG_DEBUG("SYS  | uptime=%lu s CPU=%lu MHz tasks=%u (includes idle and timer)",
              (unsigned long)(xTaskGetTickCount() / configTICK_RATE_HZ),
              (unsigned long)(SystemCoreClock / 1000000U), (unsigned)uxTaskGetNumberOfTasks());
    LOG_DEBUG("GPIO | PB7 red=%s toggles=%u | SW1=%s PA8=%u (debounced)",
              (GPIO_OCTL(BSP_LED_PORT) & LED_RED) ? "OFF" : "ON", count,
              pressed ? "DOWN" : "UP", pressed ? 0U : 1U);
    LOG_DEBUG("HEAP | used=%u/%u B (%u.%02u%%) free=%u B min_free=%u B",
              used, (unsigned)configTOTAL_HEAP_SIZE, pct / 100U, pct % 100U, free_bytes,
              (unsigned)xPortGetMinimumEverFreeHeapSize());
    log_report_status();
    task_stats_report();
}

#ifdef RAM_DEMO
/* 仅实验固件：记录正在测试的任务，其他任务分配失败仍走原来的故障处理。 */
#define DEMO_BLOCK 256U
static TaskHandle_t volatile demo_owner;
static volatile bool demo_failed;

static void run_heap_demo(void)
{
    /* 指针表放在静态区，避免实验本身耗尽 monitor 的任务栈。
     * heap_4 每次还会分配块头，因此表长足以记录耗尽前的全部成功申请。 */
    static void *blocks[configTOTAL_HEAP_SIZE / DEMO_BLOCK];
    unsigned before = xPortGetFreeHeapSize();
    unsigned count = 0;
    demo_failed = false;
    demo_owner = xTaskGetCurrentTaskHandle();
    while (count < sizeof(blocks) / sizeof(blocks[0])) {
        void *block = pvPortMalloc(DEMO_BLOCK);
        if (!block) {
            break;
        }
        blocks[count++] = block;
    }
    demo_owner = NULL;
    unsigned low = xPortGetFreeHeapSize();
    if (demo_failed) {
        bsp_led_on(LED_BLUE);
    }
    /* 先归还所有块，再格式化日志。失败的 NULL 指针从未被解引用。 */
    for (unsigned i = 0; i < count; ++i) {
        vPortFree(blocks[i]);
        blocks[i] = NULL;
    }
    unsigned after = xPortGetFreeHeapSize();
    LOG_INFO("DEMO | before=%u B free, allocated %u x %u B plus heap headers", before, count, DEMO_BLOCK);
    if (demo_failed) {
        LOG_WARN("DEMO | malloc(%u) returned NULL, free=%u B, malloc failure hook fired", DEMO_BLOCK, low);
    } else {
        LOG_ERROR("DEMO | expected failure hook was not observed");
    }
    LOG_INFO("DEMO | released %u blocks, free=%u B, restored=%s", count, after, before == after ? "YES" : "NO");
}
#endif

static void monitor_task(void *arg)
{
    (void)arg;
    bool pressed = bsp_key_pressed();
    unsigned changed = 0;
    TickType_t last = xTaskGetTickCount();
    TickType_t report = last;
    report_board();
#ifdef RAM_DEMO
    LOG_INFO("HEAP DEMO | Press SW1 to exhaust and restore the FreeRTOS heap. Blue = failure observed.");
#endif
    report_status(pressed);
    for (;;) {
        xTaskDelayUntil(&last, pdMS_TO_TICKS(KEY_SAMPLE_MS));
        /* 连续三次采样都与原状态不同才确认变化，长按只输出一次。 */
        bool sample = bsp_key_pressed();
        if (sample == pressed) {
            changed = 0;
        } else if (++changed == 3U) {
            pressed = sample;
            changed = 0;
#ifdef RAM_DEMO
            if (pressed) {
                run_heap_demo();
                /* 避免实验与周期报告同时填满串口队列。 */
                report = last;
            } else {
                bsp_led_off(LED_BLUE);
            }
#endif
            LOG_INFO("SW1 %s", pressed ? "pressed (PA8 LOW)" : "released (PA8 HIGH)");
        }
        /* 无符号差值允许节拍计数器回绕。 */
        if (last - report >= pdMS_TO_TICKS(REPORT_MS)) {
            report = last;
            report_status(pressed);
        }
    }
}
#endif

/* 栈溢出钩子(configCHECK_FOR_STACK_OVERFLOW = 2) */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

/* 堆分配失败钩子(configUSE_MALLOC_FAILED_HOOK = 1) */
void vApplicationMallocFailedHook(void)
{
#ifdef RAM_DEMO
    /* 只允许本次实验返回。钩子中不打印、不申请内存。 */
    if (demo_owner && demo_owner == xTaskGetCurrentTaskHandle()) {
        demo_failed = true;
        return;
    }
#endif
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

int main(void)
{
    /* FreeRTOS 要求:4 位抢占优先级,0 位子优先级 */
    nvic_priority_group_set(NVIC_PRIGROUP_PRE4_SUB0);
    SystemCoreClockUpdate();
    bsp_led_init(LED_RED);
#ifdef RAM_DEMO
    bsp_led_init(LED_BLUE);
#endif
    if (!log_init() || xTaskCreate(led_task, "led", LED_STACK_WORDS, NULL, 2, NULL) != pdPASS) {
        for (;;) {}
    }
#ifdef LOG_ENABLE_DEBUG
    bsp_key_init();
    if (xTaskCreate(monitor_task, "monitor", MONITOR_STACK_WORDS, NULL, 2, NULL) != pdPASS) {
        for (;;) {}
    }
#endif
    vTaskStartScheduler();

    for (;;) {
    }
}
