#ifndef FRTOS_CONTROL_BSP_H
#define FRTOS_CONTROL_BSP_H

#include <stdbool.h>
#include "gd32f30x.h"

/* RGB 共阳，低电平点亮。可用 | 组合多个通道。 */
#define BSP_LED_PORT GPIOB
#define BSP_LED_RCU  RCU_GPIOB
#define LED_RED      GPIO_PIN_7
#define LED_GREEN    GPIO_PIN_6
#define LED_BLUE     GPIO_PIN_8
#define LED_ALL      (LED_RED | LED_GREEN | LED_BLUE)

void bsp_led_init(uint32_t leds);
void bsp_led_on(uint32_t leds);
void bsp_led_off(uint32_t leds);
void bsp_led_toggle(uint32_t leds);

/* SW1 外部上拉，返回未消抖的按下状态。 */
#define BSP_KEY_PORT GPIOA
#define BSP_KEY_RCU  RCU_GPIOA
#define BSP_KEY_PIN  GPIO_PIN_8
void bsp_key_init(void);
bool bsp_key_pressed(void);

/* H6 使用物理脚号 1～6。先初始化，再按配置方向读写。 */
typedef enum {
    BSP_H6_1 = 1, /* PA12 */
    BSP_H6_2,     /* PA11 */
    BSP_H6_3,     /* PB11 */
    BSP_H6_4,     /* PB10 */
    BSP_H6_5,     /* PB0  */
    BSP_H6_6      /* PB9  */
} bsp_h6_pin_t;

/* 输入为浮空，输出为推挽。true 表示参数有效，不检查引脚是否已初始化。
 * bsp_h6_read 的返回值表示调用是否成功，实际电平通过 *high 返回。 */
bool bsp_h6_init_input(bsp_h6_pin_t pin);
bool bsp_h6_init_output(bsp_h6_pin_t pin, bool initial_high);
bool bsp_h6_write(bsp_h6_pin_t pin, bool high);
bool bsp_h6_read(bsp_h6_pin_t pin, bool *high);

/* 日志使用 PA9 发送，谐波演示另启用 PA10 接收参数。 */
void bsp_log_uart_init(void);
void bsp_log_uart_send(const char *data, uint16_t size);
#define BSP_DAP_USART     USART0
#define BSP_DAP_PORT      GPIOA
#define BSP_DAP_TX_PIN    GPIO_PIN_9
#define BSP_DAP_RX_PIN    GPIO_PIN_10
#define BSP_SWD_PORT      GPIOA
#define BSP_SWDIO_PIN     GPIO_PIN_13
#define BSP_SWCLK_PIN     GPIO_PIN_14

/* FPGA TP1～TP8 顺序对应 PA0～PA7。 */
#define BSP_FPGA_PORT     GPIOA
#define BSP_FPGA_PINS     (GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | \
                           GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7)

#define BSP_LCD_SPI       SPI1
#define BSP_LCD_SPI_PORT  GPIOB
#define BSP_LCD_SCK_PIN   GPIO_PIN_13
#define BSP_LCD_MISO_PIN  GPIO_PIN_14
#define BSP_LCD_MOSI_PIN  GPIO_PIN_15
#define BSP_LCD_CS_PORT   GPIOB
#define BSP_LCD_CS_PIN    GPIO_PIN_12
#define BSP_LCD_DC_PORT   GPIOC
#define BSP_LCD_DC_PIN    GPIO_PIN_13
#define BSP_LCD_RST_PORT  GPIOB
#define BSP_LCD_RST_PIN   GPIO_PIN_2
#define BSP_LCD_BLK_PORT  GPIOB
#define BSP_LCD_BLK_PIN   GPIO_PIN_1

/* 使用 SD 卡前需释放 JTAG 引脚，保留 SWD。 */
#define BSP_SD_SPI        SPI2
#define BSP_SD_SPI_PORT   GPIOB
#define BSP_SD_SCK_PIN    GPIO_PIN_3
#define BSP_SD_MISO_PIN   GPIO_PIN_4
#define BSP_SD_MOSI_PIN   GPIO_PIN_5
#define BSP_SD_CS_PORT    GPIOA
#define BSP_SD_CS_PIN     GPIO_PIN_15

#endif
