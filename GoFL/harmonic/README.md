# LogicPi G1 单相谐波发生器

在本目录执行以下命令。SRAM 下载会替换当前运行的 FPGA 逻辑，断电失效，保留原 Flash 镜像。

```sh
apio build
apio upload -e sram
```

上传时 program.sh 从布局结果重新打包并启用 MSPI 引脚复用，下载 `_build/sram/id.fs`。不要直接下载默认的 hardware.fs。如果 Apio 无法访问 libusb，请在能访问 USB JTAG 的本机终端运行。只下载 FPGA 时，原 GD32 监控程序仍会打印任务状态。显示波形还需要配套 GD32 固件。

从本目录切换到 MCU 工程，按需编译。执行 xmake flash 会覆盖 MCU 原固件。

```sh
cd ../../Frtos_Control
xmake f -p cross -a cortex-m4 -m release --fpga_wave=y --harmonic_demo=n --ram_demo=n
xmake
xmake flash
./HarmonicDemo/host/run.sh
```

连接 DAPLink 串口 115200 8N1，按 SW1 切换 0% 与 20% 五次谐波。恢复原监控构建用 `xmake f -m debug --fpga_wave=n --harmonic_demo=n` 后重新编译。切换回 MCU 模拟时也要关闭 fpga_wave。

| GD32 | FPGA | 用途 |
|---|---|---|
| PA1 | J11 | MCU 输出谐波使能 |
| PA2 | K11 | QIO2，双向 |
| PA3 | D14 | QIO3，双向 |
| PA4 | E15 | MCU 输出低有效片选 |
| PA5 | L12 | SPI0 SCK |
| PA6 | L13 | QIO1，单线阶段为 MISO |
| PA7 | L16 | QIO0，单线阶段为 MOSI |

T7 上拉按《立创逻辑派FPGA_G1_IO.cst》。PA1～PA7 的管脚按《逻辑派引脚分配表》第 2 页。PA1 在本演示为 ARM 输出、FPGA 输入，未启用 RTS。外部 Flash 引脚来自原理图 U30。

## GD32 与 FPGA 的 QSPI

复用 eSpi/rtl/spi_v3.v 和 GD32F303CBT6/User/fpga_link.c 的物理接线、单线命令、换向、低字节优先及退出顺序。此版端点是波形快照和参数寄存器，没有移植 eSpi 的回环 FIFO、IRQ、READY 或完整寄存器表。PA0 空闲，PA1 仍用于波形选择。两个工程的固件请勿混搭。W25Q64 使用另一组普通 SPI。

1. 上电先以 SPI0 Mode 0、APB2/128 读 5 字参数状态。校验 DA7A 和异或字，通过后才启用 PA1 输出。状态 bit7 为四线能力。PA2、PA3 仅在四线事务期间复用。
2. 波形读取发送单线 E5，随后主机置 QMOD、QRD，4 个换向时钟内 FPGA 释放总线。四线数据低字节先出，每字节高半字节先出，如 BEEF 为 E F B E。GD32 按 8 位 DMA 收 270 字节，丢弃首 2 字节，再解析 134 字。CS 拉高后再清 QMOD/QRD。
3. 保存参数发单线 64，随后四线发送 5 个小端字，合计 28 拍。主机用单线查询命令核对保存票号和状态。短写用轮询，波形读取用 DMA。参数查询和旧版兼容路径保留 16 位单线 SPI。
4. APB2 为 120 MHz 时，四线时钟为 3.75 MHz。波形帧 548 拍，纯时钟时间约 146 µs，不含软件开销和字节间隙。串口依然按 1、2 或 4 Hz 上报。上位机和日志显示 BUS=QSPI。若连续 3 帧传输或校验失败会退回 BUS=SPI，按 SW4 重试协商。连接逻辑分析仪时可从 TP3～TP8 观察 PA2～PA7。

50 MHz 分数分频得到 6400 Hz 采样节拍。ROM 查表生成 50 Hz 基波和可选 250 Hz 谐波。每次冻结完整一周期等待主机读取，约每秒 4 帧快照，周期之间有间隔。每次读 134 个 16 位字，依次为 A55A、模式、128 个有符号采样值（每单位 100 计数）、校验、5AA5、两个 ID 扩展字。校验从零开始逐点循环左移一位再异或原始采样字。

DMA0 CH2 发空字产生时钟，CH1 接收结束通知任务。串口逐帧发送 8 行 WAVE 和一行 FPGA 指标。上位机只显示完整波形。仿真用 Icarus Verilog。

```sh
iverilog -g2012 -o /tmp/h5_tb rtl/*.v sim/harmonic_tb.v
vvp /tmp/h5_tb
```

## W25Q64 识别和参数存储

FPGA 配置完成约 1.31 ms 后，用 M9 片选、L10 时钟、R10 输出、P10 输入发送一次 0x9F。SPI Mode 0，12.5 MHz，后续 24 位移入 JEDEC ID。要重新探测需要重新配置 FPGA。识别成功后扫描两个参数扇区。上电时只读，只有收到完整保存指令才尝试写入。

保留原 132 字波形帧，追加两个 16 位字，预期 9FEF、4017，原采样校验不包含这两个字。旧 FPGA 缺少 9F 标记时不输出 ID。新 ARM 在每条 FPGA RMS 日志尾追加 JEDEC=xxxxxx。EF4017 匹配预期，000000 或 FFFFFF 请检查引脚复用、接线和片选，其他 ID 需核对料号。匹配仅表明读 ID 通路可用，不证明存储区可写或空闲。

### 参数区与保存验证

新版 FPGA 与 ARM 必须配套。第一次测试按照上面的顺序先用 SRAM 再烧 ARM，关闭旧上位机和串口终端。连接新版上位机后点「载入已存」。若显示参数接口未响应，检查两端固件和 PA7；若显示锁定，不要强制擦除。确认下面两个扇区可用，有重要数据先备份。即使 FPGA 临时加载在 SRAM，点击「保存到板卡」仍会写外部 Flash。

| 地址范围 | 用途 |
|---|---|
| 0x000000–0x1FFFFF | 启动镜像预留，program.sh 检查打包后的大小 |
| 0x200000–0x200FFF | A，4 KiB |
| 0x201000–0x201FFF | B，4 KiB |

仅在 ID 为 EF4017 时尝试写入。每条记录 16 字节，依次为四字节 HP01、32 位序号、16 位参数反码、16 位参数和 CRC-32/MPEG-2，按大端排列。启动读取完整扇区，取序号最新的有效记录。未知标记或记录后非全 FF 会锁定保存。保存只更新非活动区，轮询 BUSY 后回读校验。同值不重复写。若掉电造成部分擦除，另一份有效记录仍可读，保护可能锁定下一次写入。

单线参数命令单独拉低 CS，共 5 个 16 位字。MOSI 为 C35A、操作码（5244 查询或 53AC 保存）、参数、参数反码、5AC3。参数高字节是阈值，bit4 为谐波开关，低四位为上报 Hz。四线写仅传送这 5 字载荷，无同帧回包。单线查询 MISO 首字忽略，后四字为 DA7A、状态、已存参数和前三者异或。状态高字节是保存请求计数，bit4 为存档有效，低四位 0～6 分别为启动、空、已加载、忙、保存成功、锁定和错误。ARM 查询计数及结果，确认完成后才返回 EXTSAVED。

上位机选择阈值 25%、五次 20%、2 Hz，保存后应看到 CFG EXTSAVED 25 1 2。临时应用 10%，再载入已存，检查返回 CFG EXTLOAD 25 1 2。按 SW4 只复位 MCU 可验证参数通信。要验证真正掉电恢复，固化后整板断电再上电，或断电后重新下载 SRAM 版再点「载入已存」。关闭其他使用 JTAG 的程序，固化时不要同时执行保存操作。

## 固化到板载 W25Q64

确认当前 SRAM 版波形和 JEDEC ID 正常后，在 GoFL/harmonic 目录执行 `apio upload -e flash`。此操作从地址 0 开始擦写，覆盖旧 FPGA 启动镜像。若需保留原镜像或用户数据，请先备份。默认 `apio upload` 仍仅下载到 SRAM。

Flash 和 SRAM 均通过 program.sh 启用 MSPI 引脚复用。固化时使用 _build/flash/id.fs，logicpi 写入后从地址 0 回读并比较整个镜像。看到 [Flash] Verified all ... bytes 后再断电重启，检查上位机能否自动恢复 FPGA 波形和 EF4017。首次升级需要同时更新 GD32 采集固件，后续只固化同版 FPGA 无需再刷 ARM。
