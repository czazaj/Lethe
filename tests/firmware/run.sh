#!/bin/sh
# Needs a host gcc. Unused HAL-dependent code is discarded at link time.
set -e
cd "$(dirname "$0")/../.."
F=firmware/lethe
INC="-I$F/Core/Inc $(find $F/Drivers $F/Middlewares -name '*.h' -exec dirname {} \; | grep -v 'IAR\|RVDS' | sort -u | sed 's/^/-I/' | tr '\n' ' ')"
OUT=$(mktemp -d)
# FRAM_config.c: only the two pure functions are linked from it.
for f in tests/firmware/test_reset.c $F/Core/Src/Gateway_Handle.c $F/Core/Src/FRAM_config.c; do
    gcc -c -w -ffunction-sections -fdata-sections -DSTM32F413xx -DUSE_HAL_DRIVER $INC "$f" -o "$OUT/$(basename "$f" .c).o"
done
objcopy --weaken-symbol=Flash_Config_GetData --weaken-symbol=Flash_Config_GetDefaultData "$OUT/FRAM_config.o"
gcc "$OUT"/*.o -Wl,--gc-sections -Wl,--unresolved-symbols=ignore-all -static -o "$OUT/t"
"$OUT/t"
for f in tests/firmware/test_rails.c $F/Core/Src/Voltage_controller.c; do
    gcc -c -w -DSTM32F413xx -DUSE_HAL_DRIVER $INC "$f" -o "$OUT/r_$(basename "$f" .c).o"
done
gcc "$OUT"/r_*.o -o "$OUT/r"
"$OUT/r"
rm -rf "$OUT"
