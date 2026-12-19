all : flash

TARGET:=ls10

TARGET_MCU?=CH32V003

# Options that reduce code size: the CH32V003 has 16KB of flash.
EXTRA_CFLAGS:=-msave-restore -fno-inline-small-functions -finline-limit=0 -fno-jump-tables -fno-caller-saves
# Size tuning that makes room for PWM with every feature kept. Measured
# with PWM on (bytes free of 16384): GCC 13.2 32, xPack 14.2 44, xPack 15.2
# 280; without these flags GCC 13.2 and 14.2 overflow by 192 and 176. They
# change only how the code is generated (cost model for size, no tail
# calls, no loop-invariant hoisting), not what it does, and leave RAM use
# as it was (-msmall-data-limit is not raised: ch32fun puts .srodata in
# RAM). Add -DFUNCONF_DEBUG_HARDFAULT=0 for about 100 more bytes, at the
# cost of ch32fun's register dump on a crash.
SIZE_FLAGS?=-mtune=size -fno-optimize-sibling-calls -fno-move-loop-invariants
EXTRA_CFLAGS+=$(SIZE_FLAGS)

# files are the module filesystem: basic.h maps hw_f* to fs_*; board.h
# (this directory) describes the board to the shared module code
EXTRA_CFLAGS+=-DHW_FILES_FS -DHW_PWM -I.
ADDITIONAL_C_FILES:=../../basic.c fram.c ../../fs/fs.c ../../sechs/sechs.c
include ch32fun/ch32fun/ch32fun.mk

# LS10 fills its 16KB flash almost exactly; older compilers make larger
# code (GCC 12: 212 bytes too many). README: "LS10 and LS11".
GCC_MAJOR:=$(shell $(PREFIX)-gcc -dumpversion 2>/dev/null | cut -d. -f1)
ifneq ($(GCC_MAJOR),)
ifeq ($(shell [ "$(GCC_MAJOR)" -lt 13 ] 2>/dev/null && echo old),old)
$(warning LS10 needs GCC 13 or newer to fit its 16KB flash; this is GCC $(GCC_MAJOR) ($(PREFIX)-gcc). See README.md, "LS10 and LS11")
endif
endif

flash : cv_flash
clean : cv_clean
