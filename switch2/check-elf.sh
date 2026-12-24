#!/bin/bash
# The checks an ELF passes before it becomes an NRO (switch/Makefile, GOW3_SW2=1), after blur-nx's and murasama's:
#   1. nand-guard.sh: no linked function that writes to the console's NAND or system storage
#   2. tools/svc_audit.py: no SVC kaiHEN refuses (it ends the program: 0x01-0x29, 0x2C-0x2D, 0x32-0x36 and 0x80 are
#      allowed) and no read of cntvct_el0 (also fatal there)
#   3. no request for the clock services or audout (apm is opened by libounce's own applet start-up): a lookup of a service that is not registered never returns
#   switch2/check-elf.sh <file.elf>
set -euo pipefail
ELF=${1:?usage: $0 <file.elf>}
HERE=$(cd "$(dirname "$0")" && pwd)
BIN=${DEVKITPRO:-/opt/devkitpro}/devkitA64/bin/aarch64-none-elf-
bash "$HERE/nand-guard.sh" "$ELF"
"${BIN}objdump" -d --no-show-raw-insn "$ELF" | python3 "$HERE/tools/svc_audit.py"
if "${BIN}nm" "$ELF" | grep -E ' [Tt] (clkrst|pcv|audout)Initialize$'; then
    echo "check-elf: a service that may not exist under kaiHEN is linked" >&2
    exit 1
fi
echo "check-elf: $(basename "$ELF") OK"
