################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (14.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Core/Src/ADC.c \
../Core/Src/Debug.c \
../Core/Src/Demo.c \
../Core/Src/FRAM_config.c \
../Core/Src/Gateway_Handle.c \
../Core/Src/Interface.c \
../Core/Src/LED_controller.c \
../Core/Src/Menu.c \
../Core/Src/RTC.c \
../Core/Src/Scheduler.c \
../Core/Src/Temperature_controller.c \
../Core/Src/Voltage_controller.c \
../Core/Src/Water_controller.c \
../Core/Src/esp32.c \
../Core/Src/freertos.c \
../Core/Src/main.c \
../Core/Src/sh1106.c \
../Core/Src/stm32f4xx_hal_msp.c \
../Core/Src/stm32f4xx_hal_timebase_tim.c \
../Core/Src/stm32f4xx_it.c \
../Core/Src/syscalls.c \
../Core/Src/sysmem.c \
../Core/Src/system_stm32f4xx.c 

OBJS += \
./Core/Src/ADC.o \
./Core/Src/Debug.o \
./Core/Src/Demo.o \
./Core/Src/FRAM_config.o \
./Core/Src/Gateway_Handle.o \
./Core/Src/Interface.o \
./Core/Src/LED_controller.o \
./Core/Src/Menu.o \
./Core/Src/RTC.o \
./Core/Src/Scheduler.o \
./Core/Src/Temperature_controller.o \
./Core/Src/Voltage_controller.o \
./Core/Src/Water_controller.o \
./Core/Src/esp32.o \
./Core/Src/freertos.o \
./Core/Src/main.o \
./Core/Src/sh1106.o \
./Core/Src/stm32f4xx_hal_msp.o \
./Core/Src/stm32f4xx_hal_timebase_tim.o \
./Core/Src/stm32f4xx_it.o \
./Core/Src/syscalls.o \
./Core/Src/sysmem.o \
./Core/Src/system_stm32f4xx.o 

C_DEPS += \
./Core/Src/ADC.d \
./Core/Src/Debug.d \
./Core/Src/Demo.d \
./Core/Src/FRAM_config.d \
./Core/Src/Gateway_Handle.d \
./Core/Src/Interface.d \
./Core/Src/LED_controller.d \
./Core/Src/Menu.d \
./Core/Src/RTC.d \
./Core/Src/Scheduler.d \
./Core/Src/Temperature_controller.d \
./Core/Src/Voltage_controller.d \
./Core/Src/Water_controller.d \
./Core/Src/esp32.d \
./Core/Src/freertos.d \
./Core/Src/main.d \
./Core/Src/sh1106.d \
./Core/Src/stm32f4xx_hal_msp.d \
./Core/Src/stm32f4xx_hal_timebase_tim.d \
./Core/Src/stm32f4xx_it.d \
./Core/Src/syscalls.d \
./Core/Src/sysmem.d \
./Core/Src/system_stm32f4xx.d 


# Each subdirectory must supply rules for building sources it contributes
Core/Src/%.o Core/Src/%.su Core/Src/%.cyclo: ../Core/Src/%.c Core/Src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F413xx -c -I../Core/Inc -I"C:/Users/czazaj/Desktop/wszystko/projekty/lethe/firmware/lethe/Drivers/u8g2/csrc" -I"C:/Users/czazaj/Desktop/wszystko/projekty/lethe/firmware/lethe/Drivers/u8g2" -I../Drivers/STM32F4xx_HAL_Driver/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32F4xx/Include -I../Drivers/CMSIS/Include -I../Middlewares/Third_Party/FreeRTOS/Source/include -I../Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2 -I../Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM4F -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -ftls-model=local-exec -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Core-2f-Src

clean-Core-2f-Src:
	-$(RM) ./Core/Src/ADC.cyclo ./Core/Src/ADC.d ./Core/Src/ADC.o ./Core/Src/ADC.su ./Core/Src/Debug.cyclo ./Core/Src/Debug.d ./Core/Src/Debug.o ./Core/Src/Debug.su ./Core/Src/Demo.cyclo ./Core/Src/Demo.d ./Core/Src/Demo.o ./Core/Src/Demo.su ./Core/Src/FRAM_config.cyclo ./Core/Src/FRAM_config.d ./Core/Src/FRAM_config.o ./Core/Src/FRAM_config.su ./Core/Src/Gateway_Handle.cyclo ./Core/Src/Gateway_Handle.d ./Core/Src/Gateway_Handle.o ./Core/Src/Gateway_Handle.su ./Core/Src/Interface.cyclo ./Core/Src/Interface.d ./Core/Src/Interface.o ./Core/Src/Interface.su ./Core/Src/LED_controller.cyclo ./Core/Src/LED_controller.d ./Core/Src/LED_controller.o ./Core/Src/LED_controller.su ./Core/Src/Menu.cyclo ./Core/Src/Menu.d ./Core/Src/Menu.o ./Core/Src/Menu.su ./Core/Src/RTC.cyclo ./Core/Src/RTC.d ./Core/Src/RTC.o ./Core/Src/RTC.su ./Core/Src/Scheduler.cyclo ./Core/Src/Scheduler.d ./Core/Src/Scheduler.o ./Core/Src/Scheduler.su ./Core/Src/Temperature_controller.cyclo ./Core/Src/Temperature_controller.d ./Core/Src/Temperature_controller.o ./Core/Src/Temperature_controller.su ./Core/Src/Voltage_controller.cyclo ./Core/Src/Voltage_controller.d ./Core/Src/Voltage_controller.o ./Core/Src/Voltage_controller.su ./Core/Src/Water_controller.cyclo ./Core/Src/Water_controller.d ./Core/Src/Water_controller.o ./Core/Src/Water_controller.su ./Core/Src/esp32.cyclo ./Core/Src/esp32.d ./Core/Src/esp32.o ./Core/Src/esp32.su ./Core/Src/freertos.cyclo ./Core/Src/freertos.d ./Core/Src/freertos.o ./Core/Src/freertos.su ./Core/Src/main.cyclo ./Core/Src/main.d ./Core/Src/main.o ./Core/Src/main.su ./Core/Src/sh1106.cyclo ./Core/Src/sh1106.d ./Core/Src/sh1106.o ./Core/Src/sh1106.su ./Core/Src/stm32f4xx_hal_msp.cyclo ./Core/Src/stm32f4xx_hal_msp.d ./Core/Src/stm32f4xx_hal_msp.o ./Core/Src/stm32f4xx_hal_msp.su ./Core/Src/stm32f4xx_hal_timebase_tim.cyclo ./Core/Src/stm32f4xx_hal_timebase_tim.d ./Core/Src/stm32f4xx_hal_timebase_tim.o ./Core/Src/stm32f4xx_hal_timebase_tim.su ./Core/Src/stm32f4xx_it.cyclo ./Core/Src/stm32f4xx_it.d ./Core/Src/stm32f4xx_it.o ./Core/Src/stm32f4xx_it.su ./Core/Src/syscalls.cyclo ./Core/Src/syscalls.d ./Core/Src/syscalls.o ./Core/Src/syscalls.su ./Core/Src/sysmem.cyclo ./Core/Src/sysmem.d ./Core/Src/sysmem.o ./Core/Src/sysmem.su ./Core/Src/system_stm32f4xx.cyclo ./Core/Src/system_stm32f4xx.d ./Core/Src/system_stm32f4xx.o ./Core/Src/system_stm32f4xx.su

.PHONY: clean-Core-2f-Src

