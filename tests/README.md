# Tests

- Firmware (host gcc): `tests/firmware/run.sh`
- PC app: `cd software/pc && python lethe_pc_app_V0_9.py --self-test && python -m unittest test_lethe_pc`

## Hardware checklist
1. Boot log on USART2: all tasks created; note the free heap.
2. Reset each LED colour and water output, then both "Reset all", with auto-save off and on.
3. Reboot: saved resets persist, unsaved ones do not.
4. Reset during the demo: after it ends the reset schedule applies.
5. Set a LED manually, reset that colour: the schedule replaces the manual value.
6. Five temperatures shown; unplug each NTC ("sensor fault"); unplug SHT41.
7. Stop the STM32 (stale) and the ESP32 (offline): no old value shown as current.
