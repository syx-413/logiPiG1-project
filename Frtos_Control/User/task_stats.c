#ifdef LOG_ENABLE_DEBUG
#include "task_stats.h"
#include "gd32f30x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"

/* DWT 是内核调试单元。CYCCNT 每个内核时钟周期加 1，不占用外设定时器。 */
static uint32_t last_cycle;
static uint64_t total_cycles;

void runtime_clock_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    last_cycle = DWT->CYCCNT;
    total_cycles = 0;
}

uint64_t runtime_cycles(void)
{
    /* 120 MHz 时 32 位计数约 35.8 秒回绕。每次切换任务都累加无符号差值，
     * 两次读数间隔小于一次回绕周期即可。由内核在调度保护下调用。 */
    uint32_t now = DWT->CYCCNT;
    total_cycles += (uint32_t)(now - last_cycle);
    last_cycle = now;
    return total_cycles;
}

static const char *state_name(eTaskState state)
{
    switch (state) {
    case eRunning:   return "RUN";
    case eReady:     return "READY";
    case eBlocked:   return "BLOCK";
    case eSuspended: return "SUSPEND";
    case eDeleted:   return "DELETED";
    default:         return "UNKNOWN";
    }
}

#define MAX_TASKS 8U
typedef struct {
    UBaseType_t id;
    uint64_t cycles;
} sample_t;

/* 快照放在静态 RAM 中，避免每次报告都在 monitor 栈上创建大数组。 */
static TaskStatus_t tasks[MAX_TASKS];
static sample_t previous[MAX_TASKS];
static UBaseType_t previous_count;
static uint64_t previous_time;

void task_stats_report(void)
{
    uint64_t now = 0;
    UBaseType_t count = uxTaskGetSystemState(tasks, MAX_TASKS, &now);
    if (!count) {
        previous_count = 0;
        LOG_WARN("Task snapshot unavailable: check MAX_TASKS");
        return;
    }

    uint64_t elapsed = now - previous_time;
    if (!previous_count) {
        LOG_DEBUG("CPU  | Collecting first sample, per-task usage follows next time");
    } else if (!elapsed) {
        LOG_WARN("CPU  | DWT counter stopped, usage unavailable");
    } else {
        LOG_DEBUG("TASK | Name     Pri State    CPU (interval)  Stack peak / min free");
        for (UBaseType_t i = 0; i < count; ++i) {
            const TaskStatus_t *t = &tasks[i];
            /* 任务的排列顺序会变化，按内核分配的任务编号匹配上一次采样。 */
            UBaseType_t j = 0;
            while (j < previous_count && previous[j].id != t->xTaskNumber) {
                ++j;
            }
            if (j == previous_count) {
                LOG_DEBUG("TASK | %s new task, sampling", t->pcTaskName);
                continue;
            }
            uint64_t used = t->ulRunTimeCounter - previous[j].cycles;
            /* 用万分比显示两位小数，避免引入浮点 printf。 */
            unsigned cpu = (unsigned)((used * 10000U + elapsed / 2U) / elapsed);
            /* 空闲任务只在其他任务都不就绪时运行，因此用 100% 减去它的占比。 */
            if (t->xHandle == xTaskGetIdleTaskHandle()) {
                unsigned busy = cpu <= 10000U ? 10000U - cpu : 0U;
                LOG_DEBUG("CPU  | busy=%u.%02u%% idle=%u.%02u%% (DWT estimate)",
                          busy / 100U, busy % 100U, cpu / 100U, cpu % 100U);
            }
            /* Cortex-M 栈向低地址增长。栈顶已对齐，按可用范围估算峰值。 */
            unsigned words = (unsigned)(t->pxEndOfStack - t->pxStackBase) + 1U;
            unsigned left = t->usStackHighWaterMark;
            unsigned peak = left < words ? (words - left) * 100U / words : 0U;
            LOG_DEBUG("TASK | %-8s P%u  %-7s  %3u.%02u%%          %3u%% / %u B",
                      t->pcTaskName, (unsigned)t->uxCurrentPriority, state_name(t->eCurrentState),
                      cpu / 100U, cpu % 100U, peak, left * (unsigned)sizeof(StackType_t));
        }
    }
    for (UBaseType_t i = 0; i < count; ++i) {
        previous[i].id = tasks[i].xTaskNumber;
        previous[i].cycles = tasks[i].ulRunTimeCounter;
    }
    previous_count = count;
    previous_time = now;
}
#endif
