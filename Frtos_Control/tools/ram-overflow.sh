#!/usr/bin/env bash
# 仅在临时副本中演示静态 RAM 超限，不连接开发板。
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp -R BSP Firmware Log Middlewares User xmake.lua "$work/"
cd "$work"
# 未使用的变量可能被 --gc-sections 删除。指定链接根符号，保留实验数组。
sed -i '/^    add_ldflags(/a\        "-Wl,--undefined=demo_buffer",' xmake.lua
xmake f -p cross -a cortex-m4 -m debug
for kib in 1 16; do
    echo "=== Debug + ${kib} KiB ==="
    # 未初始化全局数组放在 .bss，增加 RAM 占用，无需写入 Flash 镜像。
    echo "unsigned char demo_buffer[$kib * 1024];" > User/ram_demo.c
    if xmake -v >build.log 2>&1; then
        arm-none-eabi-size build/cross/cortex-m4/debug/Frtos_Control.elf
        arm-none-eabi-nm -S build/cross/cortex-m4/debug/Frtos_Control.elf | grep ' B demo_buffer$'
        if [[ $kib == 16 ]]; then
            echo '16 KiB still fits. Increase the second test size.'
            exit 1
        fi
    elif [[ $kib == 16 ]] && grep -Eq 'region .*RAM.* overflowed by' build.log; then
        grep -E 'will not fit|overflowed by|RAM:' build.log | sort -u
        echo 'Expected RAM overflow detected. Original firmware unchanged.'
    else
        tail -25 build.log
        exit 1
    fi
done
