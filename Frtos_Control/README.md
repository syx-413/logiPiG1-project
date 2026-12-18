# Frtos_Control

基于 GD32F303CBT6 和 FreeRTOS。User/main.c 中的 LED 任务每 500 ms 翻转一次 PB7，完整周期约 1 秒。

使用 Xmake 和 arm-none-eabi-gcc 编译。

```sh
xmake f -p cross -a cortex-m4 -m release
xmake
```

固件位于 build/cross/cortex-m4/release/。连接 CMSIS-DAP 后执行 xmake flash 会覆盖板上固件。

## LED 板级驱动

引入 `#include "BSP.h"` 后，先用 `bsp_led_init(LED_RED)` 初始化红灯。初始状态为熄灭，绿灯和蓝灯引脚保持原配置。需要三色时改用 `bsp_led_init(LED_ALL)`。

```c
bsp_led_on(LED_RED);
bsp_led_off(LED_RED);
bsp_led_toggle(LED_RED);
```

[BSP/BSP.h](BSP/BSP.h) 封装了引脚、低电平点亮逻辑和 GPIO 操作。任务负责决定何时翻转，驱动无需依赖 FreeRTOS。翻转会先读再写，同一通道应由一个任务控制。

## 其他板级接口

[BSP.h](BSP/BSP.h) 声明接口和外设引脚，[BSP.c](BSP/BSP.c) 集中实现驱动。当前应用只初始化红灯。SW1 调用 `bsp_key_init()` 后，用 `bsp_key_pressed()` 读取按下状态，消抖由应用处理。

H6 采用物理脚号，以下示例分别演示浮空输入和推挽输出。使用前请确认外部电路允许对应方向。返回值表示参数是否合法，读取的电平通过指针返回。

```c
bool high;
bsp_h6_init_input(BSP_H6_1);
bsp_h6_read(BSP_H6_1, &high);
bsp_h6_init_output(BSP_H6_6, false);
bsp_h6_write(BSP_H6_6, true);
```

串口、FPGA、LCD 和 SD 卡目前只定义连线，详见[板级引脚对照表](BSP/引脚对照.md)。
