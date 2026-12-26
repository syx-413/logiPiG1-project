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

FPGA、LCD 和 SD 卡目前只定义连线，详见[板级引脚对照表](BSP/引脚对照.md)。

## SEGGER RTT 日志

默认通过 SWD 输出到 RTT 通道 0。首次克隆后，在 Frtos_Control 下执行以下命令。执行 `xmake rtt` 会构建、烧录并通过 probe-rs 读取日志，请先关闭占用同一探针的 OpenOCD 或 GDB 会话。

```sh
git submodule update --init -- Middlewares/SEGGER_RTT
xmake f -m debug --log_backend=rtt
xmake rtt
```

`--log_backend` 支持 `rtt`、`uart` 和 `both`。双输出时用另一个终端运行 `xmake monitor` 查看串口。RTT 上行缓冲区在 `Log/SEGGER_RTT_Conf.h` 中配置为 2048 字节，空间不足时跳过整条日志。Debug 报告中的 RTT dropped 统计这类丢弃，LOG dropped 统计队列丢弃。

## DAPLink 串口日志

用 USB 连接 DAPLink，终端设为 115200、8N1、无流控。日志从 PA9（USART0 TX）发出，普通监控固件未启用 PA10，谐波演示使用 PA10 接收参数。调试器暂停 MCU 时，任务暂停，恢复运行后继续输出。

```sh
xmake f -m debug --log_backend=uart
xmake
xmake monitor -f
```

最后一条命令会烧录并打开串口。只观察已烧录的程序用 `xmake monitor`。多个串口时用 `xmake monitor -p /dev/ttyACM0` 指定设备。打开终端后按 SW4 复位，可重新查看启动日志。

Debug 启动时及每 5 秒输出一次英文报告。用 `xmake f -m release` 切回发布模式并重新构建烧录，保留 INFO、WARN、ERROR，约每 10 秒报告一次运行状态。

在任务中引入 `log.h`，用 `LOG_INFO("count=%u", count);` 等宏，无需手动换行。使用整数或字符串，当前 nano 库未开启浮点格式化。Debug 宏在 Release 中不求值，参数里不要写改变程序状态的操作。

- 任务负责格式化，队列复制消息，日志任务独占 DMA0 通道 3。禁止从中断、故障钩子或调度器启动前调用。新增任务时要为格式化留出栈空间。
- 每行含前缀最多 125 字节，超长截断。队列在 Debug 可暂存 16 条，Release 可暂存 8 条，满时丢弃新消息。GDB 可查看 dropped 和 dma_errors。
- 时间戳使用 1 ms 系统节拍，表示任务生成消息的时间。日志启动于调度器运行之后，无法覆盖早期启动故障。

### 初次看 Debug 日志

1. 看系统时间是否持续增加。任务数包括 led、monitor、log 和内核的空闲、定时器任务。
2. 红灯每半秒翻转，连续两组报告的翻转次数通常相差 10。亮灭根据 PB7 输出寄存器判断，不能检测灯是否损坏。
3. 按下 SW1 再松开，观察低、高电平提示。每 10 ms 采样，连续三次确认才上报。按键不会改变红灯节奏。
4. 堆是 FreeRTOS 分配任务、队列等资源的空间。历史最低值只会持平或下降。任务栈显示各任务自启动以来最少剩余的字节数，持续接近零时应排查栈大小。
5. 等待发送的条数包含报告自身，非零很正常。丢弃计数增长时降低日志频率，DMA 错误增长时检查通道配置。两个数字为零也不能证明电脑已收到数据。

报告周期由 User/main.c 中的 REPORT_MS 控制。调试时暂停 CPU 会让系统节拍暂停。

### 读懂英文资源报告

启动时先读板卡信息。SYS、AHB、APB1 和 APB2 分别是系统时钟、总线时钟和两组外设总线时钟。SysTick LOAD 是节拍定时器的重载值。120 MHz 下每 1 ms 需要 120000 个时钟周期，因计数包含 0，LOAD 为 119999。

| 串口字段 | 含义与观察方法 |
| --- | --- |
| Flash image | 链接后的固件镜像占 128 KiB Flash 的比例，含初始化数据副本 |
| RAM reserved | 链接时在 32 KiB RAM 中预留的比例，包含 FreeRTOS 堆、主栈和 C 库堆。它不会随着任务运行上下波动 |
| HEAP used / free / min_free | FreeRTOS 12 KiB 堆中已占用比例、当前空闲和历史最低空闲字节数。堆已计入 RAM reserved，勿重复相加 |
| CPU busy / idle | 最近一个采样区间内，非空闲任务和空闲任务的估计占比。空闲比例高通常表示还有余力 |
| TASK Pri / State | P 后数字越大任务优先级越高。RUN 正在执行，READY 等待 CPU，BLOCK 等待时间或事件，SUSPEND 挂起。监控任务采样时通常显示 RUN |
| TASK CPU | 这段时间内任务获得的周期数占比。显示 0.00% 可能仅因占比很低 |
| Stack peak / min free | 从启动至今估算的栈使用峰值和最少剩余字节数，由栈填充区和对齐后的栈顶估算 |
| UART queue / dropped | 采样时队列占比和队列满时丢弃的新消息总数 |
| DMA errors / done / bytes | 传输错误次数、已完成的 DMA 传输次数、累计提交字节数。与电脑是否实际接收无关 |

### DWT 怎么统计 CPU

Cortex-M4 的 DWT（Data Watchpoint and Trace）内含 CYCCNT 周期计数器。以 120 MHz 为例，5 秒约 6 亿个周期。如果某任务在这段时间得到 600 万个周期，CPU 栏约为 1%。统计使用整数运算，串口显示两位小数。

内核在任务切换时累计时间。首次报告建立基准，下一次开始计算差值。中断耗时通常计入被打断的任务，正在执行的时间片要等切出才记账，百分比会有少量偏差。32 位计数器在 120 MHz 下约 35.8 秒回绕一次，程序用无符号差值累加到 64 位，要求读数间隔小于一次回绕时间。不要在其他模块清零 CYCCNT。

Debug 的 LED 和 monitor 任务分别分配 160 和 448 个 32 位字。Release 的 LED 任务还要格式化日志，保留 512 个字。修改栈大小后，建议在启动、周期报告和 SW1 操作后检查 Stack peak / min free。

Debug 最多采样 8 个任务。读取栈填充区会短暂暂停调度，做精确时序测试时建议切换到 Release。新增任务时先观察 HEAP free，再检查各任务栈余量。

### SW1 上板实验：FreeRTOS 堆分配失败

仅在实验板上运行。以下命令会覆盖当前固件并打开串口。

```sh
xmake f -m debug --ram_demo=y --log_backend=uart
xmake monitor -f
```

松开 SW1 后启动，按住 SW1 约一秒。监控任务每次申请 256 B，直到 heap_4 返回 NULL。仅对实验任务的这次失败允许钩子返回。蓝灯亮表示观察到了失败，松开熄灭。红灯应继续闪烁。实验会立即释放所有成功申请的块，无需等松开。

串口查看 before、失败时的 free 和释放后的 restored=YES。即使还有零星空闲字节，也可能放不下 256 B 和块头。min_free 保留历史最低值，复位后才重新统计。这项实验测试 FreeRTOS 堆耗尽，不会故意越界写 RAM。

实验开关保存在 Xmake 配置中，完成后重新烧录普通版。

```sh
xmake f -m debug --ram_demo=n
xmake monitor -f
```
