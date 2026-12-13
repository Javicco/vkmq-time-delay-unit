# VKMQ kanal B — STM32G030F6P6. Talab: arm-none-eabi-gcc (GNU Arm Embedded).
#   make          -> build/vkmq_b.elf, .hex, .bin
#   make flash    -> st-flash bilan yuklash (ST-Link V2)
TARGET  = vkmq_b
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
LIB     = ../lib/vkmq
SRC_C   = src/main.c src/system_stm32g0xx.c $(LIB)/vkmq_core.c $(LIB)/vkmq_b.c
SRC_S   = src/startup_stm32g030xx.s
CPU     = -mcpu=cortex-m0plus -mthumb
CFLAGS  = $(CPU) -std=c99 -Os -g -Wall -Wextra -ffunction-sections -fdata-sections \
          -DSTM32G030xx -Icmsis/core -Icmsis/device -I$(LIB)
LDFLAGS = $(CPU) -Tstm32g030f6.ld -Wl,--gc-sections -Wl,-Map=build/$(TARGET).map \
          --specs=nano.specs --specs=nosys.specs
OBJ     = $(addprefix build/,$(notdir $(SRC_C:.c=.o))) build/startup.o
vpath %.c src $(LIB)

all: build/$(TARGET).hex build/$(TARGET).bin
build:
	mkdir -p build
build/%.o: %.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/startup.o: $(SRC_S) | build
	$(CC) $(CPU) -c $< -o $@
build/$(TARGET).elf: $(OBJ)
	$(CC) $(LDFLAGS) $(OBJ) -o $@
	$(SIZE) $@
build/$(TARGET).hex: build/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@
build/$(TARGET).bin: build/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@
flash: build/$(TARGET).bin
	st-flash --reset write $< 0x08000000
clean:
	rm -rf build
.PHONY: all flash clean
