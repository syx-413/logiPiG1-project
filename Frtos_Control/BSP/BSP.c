#include "BSP.h"

/*
 * GPIO 初始化顺序：开启端口时钟 → 预置输出电平 → 配置引脚模式。
 * 固件库负责配置，运行时用 gd32f30x_gpio.h 的寄存器宏读写。
 * 例如 GPIO_PIN_7 是 1U << 7，掩码 0x80 只选择端口的第 7 位。
 *
 * static 把辅助函数限制在本文件内。inline 提示编译器展开短函数，
 * 当 high 是常量时，优化器还可以消掉分支。实际是否展开由编译器决定。
 */
static inline void gpio_write_level(uint32_t port, uint32_t mask, bool high)
{
    /* 写 1 才操作对应位，写 0 保持原值。直接赋值即可，避免用 |= 读回寄存器。 */
    if (high) {
        GPIO_BOP(port) = mask;  /* BOP 低 16 位将对应输出置高 */
    } else {
        GPIO_BC(port) = mask;   /* BC 将对应输出拉低 */
    }
}

static inline bool gpio_read_level(uint32_t port, uint32_t mask)
{
    /* ISTAT 采样引脚电平。按位与筛选引脚，再转为 true 或 false。 */
    return (GPIO_ISTAT(port) & mask) != 0U;
}

void bsp_led_init(uint32_t leds)
{
    /* PB 端口还有 LCD 等外设，只允许修改三个 LED 引脚。 */
    leds &= LED_ALL;
    rcu_periph_clock_enable(BSP_LED_RCU);
    /* 切换为输出前预置熄灭电平，避免上电时闪亮。 */
    gpio_write_level(BSP_LED_PORT, leds, true);
    gpio_init(BSP_LED_PORT, GPIO_MODE_OUT_PP, GPIO_OSPEED_50MHZ, leds);
}

void bsp_led_on(uint32_t leds)
{
    /* 共阳 LED 接 3.3 V，GPIO 拉低时电流流入引脚，灯亮。 */
    gpio_write_level(BSP_LED_PORT, leds & LED_ALL, false);
}

void bsp_led_off(uint32_t leds)
{
    gpio_write_level(BSP_LED_PORT, leds & LED_ALL, true);
}

/* 同一通道由一个任务控制，读取和写回之间可能发生任务切换。 */
void bsp_led_toggle(uint32_t leds)
{
    leds &= LED_ALL;
    /* OCTL 表示上次写入的输出值。翻转时只读一次，保留各通道的独立状态。 */
    uint32_t high = GPIO_OCTL(BSP_LED_PORT) & leds;
    uint32_t low = leds & ~high;
    /* 原来低的置高，原来高的拉低。BOP 的两组命令可在一次写入中完成。
     * 例如 PB7 原来为高，写入 1U << (7 + 16) 就会点亮红灯。 */
    GPIO_BOP(BSP_LED_PORT) = low | (high << 16);
}

void bsp_key_init(void)
{
    rcu_periph_clock_enable(BSP_KEY_RCU);
    /* R6 已提供外部上拉，SW1 按下接地，不需要 MCU 内部上拉。 */
    gpio_init(BSP_KEY_PORT, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_2MHZ, BSP_KEY_PIN);
}

bool bsp_key_pressed(void)
{
    return !gpio_read_level(BSP_KEY_PORT, BSP_KEY_PIN);
}

typedef struct {
    uint32_t port;
    uint32_t mask;
} h6_gpio_t;

/* 用排针号查端口和掩码。例如 H6 第 5 脚接 PB0，不能直接用 1U << 5。 */
static const h6_gpio_t h6[] = {
    [BSP_H6_1] = {GPIOA, GPIO_PIN_12},
    [BSP_H6_2] = {GPIOA, GPIO_PIN_11},
    [BSP_H6_3] = {GPIOB, GPIO_PIN_11},
    [BSP_H6_4] = {GPIOB, GPIO_PIN_10},
    [BSP_H6_5] = {GPIOB, GPIO_PIN_0},
    [BSP_H6_6] = {GPIOB, GPIO_PIN_9},
};

static bool h6_valid(bsp_h6_pin_t pin)
{
    return pin >= BSP_H6_1 && pin <= BSP_H6_6;
}

static bool h6_init(bsp_h6_pin_t pin, bool output, bool high)
{
    if (!h6_valid(pin)) {
        return false;
    }
    const h6_gpio_t *gpio = &h6[pin];
    rcu_periph_clock_enable(gpio->port == GPIOA ? RCU_GPIOA : RCU_GPIOB);
    if (output) {
        gpio_write_level(gpio->port, gpio->mask, high);
    }
    gpio_init(gpio->port, output ? GPIO_MODE_OUT_PP : GPIO_MODE_IN_FLOATING,
              GPIO_OSPEED_2MHZ, gpio->mask);
    return true;
}

bool bsp_h6_init_input(bsp_h6_pin_t pin)
{
    return h6_init(pin, false, false);
}

bool bsp_h6_init_output(bsp_h6_pin_t pin, bool initial_high)
{
    return h6_init(pin, true, initial_high);
}

bool bsp_h6_write(bsp_h6_pin_t pin, bool high)
{
    if (!h6_valid(pin)) {
        return false;
    }
    gpio_write_level(h6[pin].port, h6[pin].mask, high);
    return true;
}

bool bsp_h6_read(bsp_h6_pin_t pin, bool *high)
{
    if (!h6_valid(pin) || !high) {
        return false;
    }
    *high = gpio_read_level(h6[pin].port, h6[pin].mask);
    return true;
}
