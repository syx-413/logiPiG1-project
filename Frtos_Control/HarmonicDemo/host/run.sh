#!/bin/sh
set -eu
cd "$(dirname "$0")"
for py in python3 "$HOME/develop/EMS/.venv/bin/python"; do
    if "$py" -c 'import PySide6.QtSerialPort' 2>/dev/null; then
        exec "$py" monitor.py
    fi
done
exec uv run --no-project --with PySide6 monitor.py
