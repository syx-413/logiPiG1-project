#ifndef TASK_STATS_H
#define TASK_STATS_H

/* 由 monitor 任务定期调用，第一次只保存基准。 */
void task_stats_report(void);

#endif
