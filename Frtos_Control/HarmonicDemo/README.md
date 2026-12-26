# 按键演示 5 次谐波检测

GD32F303 + FreeRTOS 软件模拟，板上只用 SW1、红绿灯和 DAPLink 串口。无需外部信号源。每次生成一帧 128 点数据，代表 50 Hz 的一个周期。10 ms 是按键轮询间隔，模拟波形没有使用定时器、ADC 或 FPGA 采样。

## 在 Frtos_Control 目录运行

先用电脑验证算法，不接板也能演示。

```sh
cc -Wall -Wextra HarmonicDemo/{test,meter}.c -lm -o /tmp/h5-test
/tmp/h5-test
```

编译板端演示，输出在 build/harmonic-demo/release/。

```sh
xmake f -p cross -a cortex-m4 -m release --log_backend=both --ram_demo=n --fpga_wave=n --harmonic_demo=y
xmake
```

连接 DAPLink 后，执行 `xmake flash` 会覆盖板上固件。用 `xmake monitor` 查看串口（115200 8N1）。每秒输出一次，按 SW1 切换后立即刷新。连续三次读到变化才确认按键，长按只切换一次。

| 场景 | RMS | 基波峰值 | 5 次峰值 | H5/H1 | 灯 |
|---|---:|---:|---:|---:|---|
| 上电或再次按下 | 70.71 | 100 | 0 | 0% | 绿 |
| 按一次 SW1 | 72.11 | 100 | 20 | 20% | 红 |

演示阈值为 10%，只指示状态。恢复默认构建用 `xmake f --fpga_wave=n --harmonic_demo=n` 后执行 `xmake`。切换构建选项不会自动改写板上程序。

## 面试怎么讲

我用已知幅值的合成信号验证了一个谐波检测算法。加了 20% 的 5 次谐波，有效值只增加约 2%，所以只看有效值很难判断失真来自哪一阶。我只关心基波和 5 次，就用单频 DFT 分别计算两个频点，把正弦和余弦投影合成幅值，再计算比例。测试时还加入了不同初相和 7 次谐波，检查结果是否受干扰。

H5/H1 只表示 5 次含量。还有其他谐波时，它不能代表总谐波畸变率。接入真实数据后还要处理基波过小、频率漂移和非整周期采样。

## 串口上位机

在仓库根目录运行 `./Frtos_Control/HarmonicDemo/host/run.sh`。使用 Python 3 和 PySide6，脚本优先复用本机已安装的环境，缺少依赖时通过 uv 获取 PySide6。

1. 启动后为离线演示。点「注入 20% 五次谐波」观察红色超限状态和趋势，再点「恢复纯正弦」。
2. 连接 DAPLink，关闭占用端口的串口终端，刷新并选择端口（也可以输入路径），点击「连接串口」。此时用开发板 SW1 切换，电脑端只接收数据。
3. 日志保留最近 300 行，趋势保留最近 60 帧。超过 3.5 秒没有有效帧会显示超时。**切换数据源或拔线前先导出 CSV**，切换后会清空会话。CSV 保留最近 10000 条有效数据。
4. 串口模式的 SIM 表示板端生成的模拟信号，图表显示五次含量的变化。固件没有发送原始采样点。

Linux 虚拟串口测试可在安装 PySide6 的环境下运行 `python host/test_monitor.py`（从 HarmonicDemo 目录执行）。

## 参数管理与掉电恢复

FPGA 波形版由 FPGA 管理 W25Q64 参数，外部没有存档时可读取 GD32 旧存档，点击保存才迁移。MCU 模拟版仍使用内部 Flash。详细说明见 [FPGA 烧录与参数验证](../../GoFL/harmonic/README.md)。上位机使用 DAPLink 的 PA9 发、PA10 收，串口为 115200 8N1。只连接本项目的串口，连接时会自动发送一次读当前参数命令。旧版只发数据的固件仍可看波形，参数操作需要更新 ARM。

| 参数 | 取值 | 未保存时的出厂值 |
|---|---|---|
| 五次含量报警阈值 | 1～30%，整数，达到阈值即报警 | 10% |
| 波形 | 纯正弦或叠加 20% 五次谐波 | 纯正弦 |
| 上报频率 | 1、2、4 Hz | 4 Hz |

上报频率只影响快照刷新，不改变 FPGA 的 6400 Hz 节拍。SW1 只改当前波形。上位机的「读当前」读取运行参数，「临时应用」改 RAM，「保存到板卡」提交表单的全部参数并生效，「载入已存」用存档覆盖运行参数。没有有效存档时载入出厂值。要恢复出厂配置并持久化，选择 10%、纯正弦、4 Hz 后保存。

在 Frtos_Control 目录构建 FPGA 采集版，最后一条命令会覆盖当前 ARM 程序。

```sh
xmake f -p cross -a cortex-m4 -m release --log_backend=both --fpga_wave=y --harmonic_demo=n --ram_demo=n
xmake
xmake flash
```

重启上位机并连接。选择 25%、五次 20%、2 Hz，点击保存，确认收到 `CFG EXTSAVED 25 1 2`，此时五次含量低于阈值。再临时应用 10%，应出现超限。按 SW4 复位 MCU 后应恢复 25%，每 500 ms 一帧。整板断电时，如果 FPGA 原先仅下载到 SRAM，重新上电后要在 GoFL/harmonic 重新执行 `apio upload -e sram`。「读当前」读取运行值，「载入已存」读取 FPGA 启动扫描或最近写入后已校验的缓存。

### 串口协议

ASCII 命令末尾只发 LF。一次一条，等待 CFG 回复。示例中 25 为阈值，1 表示开启，2 为上报频率。阈值必须补足两位。

| 命令 | 作用 | 返回状态 |
|---|---|---|
| `@GET` | 读取当前 | CURRENT |
| `@SET 2512` | 临时应用 | APPLIED |
| `@SAV 2512` | 保存并应用 | EXTSAVED 或 SAVED |
| `@LOAD` | 重新载入 | EXTLOAD、LEGACY、LOADED 或 DEFAULT |

回复格式为 `CFG 状态 阈值 开关 频率`。KEY 表示按键切换，ERROR 表示参数或存储错误。超时不代表已写入，先重新读取确认。

LOCKED 表示参数区受保护，NOFPGA 表示参数接口未响应。FPGA 版保存失败不会转写 MCU。

### MCU 内部存储布局

GD32F303CBT6 的 128 KiB Flash 中，链接器限制程序使用前 124 KiB。末尾两个槽起始地址为 0x0801F000 和 0x0801F800。每条记录包含版本标记、序号、三项参数和 CRC32。启动选择序号最新且校验通过的记录。保存时仅擦写另一槽，回读一致后确认，不重复写入相同值。切勿整片擦除需要保留存档的板卡。保存时 Flash 擦写可能短暂停顿，适用于当前快照演示。

主机验证可在 HarmonicDemo 目录运行 `cc test_storage.c -o /tmp/h5-settings && /tmp/h5-settings`。该测试用内存模拟擦写，不验证实物 Flash。

## QSPI 上板检查

先在 GoFL/harmonic 目录运行 `apio upload -e sram`，然后按上文编译并烧录 FPGA 采集版 ARM，重启上位机。新固件通过单线查询判断能力，自动启用 QSPI，不新增 Xmake 选项。确认日志带有 `JEDEC=EF4017 BUS=QSPI`，SW1 切换时五次含量在 0% 与 20% 之间变化。旧谐波固件或连续传输失败时可能显示 BUS=SPI。详见 [四线协议与引脚](../../GoFL/harmonic/README.md)。
