# Machdyne BASIC for the LS30 (MSP430FR2433): docs/targets.md, LS30.
#
# Toolchains:
#   make                    TI's msp430-gcc (msp430-elf-gcc, msp430-elf-ld)
#   make TOOLCHAIN=clang    clang and GNU binutils for msp430-elf (Ubuntu:
#                           apt install clang binutils-msp430, whose tools
#                           are msp430-ld etc.: CROSS=msp430-, the default)
# Either way the target needs no device files: fr2433.h, ls30.ld, start.S.
# The firmware and the files share the 15KB of FRAM: `make` prints how much
# is left for files (GCC leaves more).
#
# Flashing, through the chip's bootloader on the Sechs pins A and B:
#   machprog msp430 flash ls30.hex          (a new module; asks to erase)
#   machprog msp430 flash ls30.hex --password old.hex    (an update)
# With machprog waiting, plug the module in: it starts the bootloader for
# anyone who addresses it at 0x48 in its first 300 ms (docs/targets.md).

TARGET ?= ls30
TOOLCHAIN ?= gcc
O ?= obj
OPTS := -DHW_PINS=8 -DHW_PROG_MODE -DSECHS_PROGRAM -DHW_PWM
SRC := ls30.c fstore.c ../../basic.c ../../sechs/sechs.c

ifeq ($(TOOLCHAIN),clang)
CROSS ?= msp430-
CC := clang --target=msp430
CFLAGS := -Oz -ffreestanding -fno-builtin -nostdinc -Iinclude \
	-isystem $(shell clang -print-resource-dir)/include
ASM := mspabi.S
LINK = $(CROSS)ld -T ls30.ld --gc-sections -Map=$(TARGET).map -o $@ $(OBJ)
else
CROSS ?= msp430-elf-
CC := $(CROSS)gcc
CFLAGS := -Os -mcpu=msp430x -mhwmult=none -ffreestanding
LINK = $(CC) $(CFLAGS) -nostdlib -T ls30.ld -Wl,--gc-sections \
	-Wl,-Map=$(TARGET).map -o $@ $(OBJ) -lgcc
endif

CFLAGS += -std=gnu99 -Wall -ffunction-sections -fdata-sections $(OPTS) -I. $(EXTRA)
ASM += start.S libc.S
OBJ := $(addprefix $(O)/,$(notdir $(SRC:.c=.o) $(ASM:.S=.o))) $(EXTRA_OBJ)

all : $(TARGET).hex

$(O)/%.o : %.c fr2433.h fstore.h ../../basic.h ../../sechs/sechs.h | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<

$(O)/%.o : ../../%.c ../../basic.h ../../fs/fs.h | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<

$(O)/%.o : ../../sechs/%.c ../../sechs/sechs.h | $(O)
	$(CC) $(CFLAGS) -c -o $@ $<

$(O)/%.o : %.S | $(O)
	$(CC) -c -o $@ $<

$(O) :
	mkdir -p $(O)

$(TARGET).elf : $(OBJ) ls30.ld
	$(LINK)
	@$(CROSS)size $@
	@s=$$($(CROSS)nm $@ | awk '$$3 == "__storage" { print $$1 }'); \
	 echo "FRAM for files: $$((0xFF80 - 0x$$s)) bytes (0x$$s-0xFF7F)"

$(TARGET).hex : $(TARGET).elf
	$(CROSS)objcopy -O ihex $< $@

clean :
	rm -rf $(O) $(TARGET).elf $(TARGET).hex $(TARGET).map

.PHONY : all clean
