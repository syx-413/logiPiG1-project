
#ifndef FRTOS_LOG_H
#define FRTOS_LOG_H

#include <stdbool.h>

/*
 * 在 main 中初始化一次。
 * 日志接口仅供调度器启动后的普通任务调用，
 * 不允许在中断服务函数中调用。
 */
bool log_init(void);

void log_write(
    const char *level,
    const char *fmt,
    ...
) __attribute__((format(printf, 2, 3)));

/* ==================== 日志等级 ==================== */

#ifdef LOG_ENABLE_DEBUG

void log_report_status(void);

#define LOG_DEBUG(...) \
    log_write("DEBUG", __VA_ARGS__)

#else

#define LOG_DEBUG(...) ((void)0)

#endif

#define LOG_INFO(...) \
    log_write("INFO", __VA_ARGS__)

#define LOG_WARN(...) \
    log_write("WARN", __VA_ARGS__)

#define LOG_ERROR(...) \
    log_write("ERROR", __VA_ARGS__)

#endif
