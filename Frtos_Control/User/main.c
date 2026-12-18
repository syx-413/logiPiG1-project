#include "BSP.h"
#include "gd32f30x_misc.h"
#include "FreeRTOS.h"
#include "task.h"

static void led_task(void *pv)
{
    (void)pv;
    for (;;) {
        bsp_led_toggle(LED_RED);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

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
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

int main(void)
{
    /* FreeRTOS 要求:4 位抢占优先级,0 位子优先级 */
    nvic_priority_group_set(NVIC_PRIGROUP_PRE4_SUB0);
    bsp_led_init(LED_RED);
    xTaskCreate(led_task, "led", 128, NULL, 2, NULL);
    vTaskStartScheduler();

    for (;;) {
    }
}
