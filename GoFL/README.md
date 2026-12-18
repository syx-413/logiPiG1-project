# LogicPi FPGA-G1 · blinky

系统时钟 T7，50 MHz。源码在 rtl，仿真在 sim，管脚与时序在 constraints，IP 放入 ip。
在项目根目录执行以下命令，或在 VS Code 运行对应的 LogicPi 任务。

- `apio test --default` 运行测试台
- `apio build` 构建普通位流
- `apio upload -e sram` 临时下载，掉电失效

板卡和烧录说明见 LOGICPI.md，文中的旧版平铺路径以当前 apio.ini 为准。
