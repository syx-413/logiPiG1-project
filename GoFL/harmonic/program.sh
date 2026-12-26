#!/bin/sh
# Apio 1.7 does not pass MSPI pin reuse to gowin_pack by default.
set -eu
mode=${2:-sram}
case "$mode" in
    sram|flash) ;;
    *) echo "Expected sram or flash" >&2; exit 2 ;;
esac
dir=$(dirname "$1")
packer=$(command -v gowin_pack || printf '%s' "$HOME/.apio/packages/oss-cad-suite/bin/gowin_pack")
"$packer" -d GW2A-18 --mspi_as_gpio -o "$dir/id.fs" "$dir/hardware.pnr.json"
if [ "$mode" = flash ]; then
    # Limit the packed boot image, not the ASCII .fs file size.
    python3 - "$dir/id.fs" <<'PYTHON'
import sys
bits = 0
with open(sys.argv[1], encoding="ascii") as file:
    for line in file:
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        if set(line) - set("01"):
            sys.exit("Unknown bitstream format")
        bits += len(line)
if not 0 < bits <= 0x200000 * 8 or bits % 8:
    sys.exit("Invalid size or overlap with W25Q64 settings")
print("Boot image bytes:", bits // 8)
PYTHON
fi
exec logicpi program "$mode" "$dir/id.fs"
