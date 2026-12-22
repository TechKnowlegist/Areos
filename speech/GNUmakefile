# speech/GNUmakefile - builds the speech engine (Flite + a small C library)
# into bin-$(ARCH)/libspeech.a, which the kernel links in.
#
# It's built apart from the rest of the kernel because it needs floating
# point maths, which the kernel itself turns off.
#
#   make             build bin-$(ARCH)/libspeech.a
#   make host-test   build bin-$(ARCH)/host_test, which runs the engine on Linux
#                    and saves a .wav: bin-$(ARCH)/host_test out.wav "Hello there"

.SUFFIXES:
.DELETE_ON_ERROR:

# Which processor to build for: x86_64 or aarch64 (ARM).
ARCH := x86_64
TOOLCHAIN_PREFIX :=

CC := $(TOOLCHAIN_PREFIX)$(if $(TOOLCHAIN_PREFIX),gcc,cc)
AR := $(TOOLCHAIN_PREFIX)ar
OPT := -O2

HEADERS := ../kernel/freestanding-c-hdrs/include

override INCLUDES := -nostdinc -isystem $(HEADERS) -I libc/include -I libc -I . \
    -I flite/include -I flite/lang/usenglish -I flite/lang/cmulex \
    -I flite/src/cg -I flite/src/regex -I flite/src/speech

ifeq ($(ARCH),aarch64)
override ARCH_FLAGS := -march=armv8-a
override KERNEL_MODEL := -mcmodel=small
else
override ARCH_FLAGS := -m64 -march=x86-64 -mno-red-zone
override KERNEL_MODEL := -mcmodel=kernel
endif

override COMMON := $(OPT) -g -pipe -std=gnu11 -ffreestanding -fno-builtin -fno-common \
    -fno-stack-protector -fno-stack-check -fno-PIC $(ARCH_FLAGS) \
    -ffunction-sections -fdata-sections

# Flite is someone else's code: build it quietly, as is.
override FLITE_WARNINGS := -w
override OUR_WARNINGS := -Wall -Wextra

override KERNEL_FLAGS := $(COMMON) $(KERNEL_MODEL)
override HOST_FLAGS := $(COMMON)

override FLITE_SRC := $(shell find flite/src flite/lang -name '*.c' | LC_ALL=C sort)
override OUR_SRC := $(wildcard libc/*.c) engine.c
override ASM_SRC := libc/setjmp-$(ARCH).S

override KOBJ := $(addprefix obj-$(ARCH)/kernel/,$(FLITE_SRC:.c=.o) $(OUR_SRC:.c=.o) $(ASM_SRC:.S=.o))
override HOBJ := $(addprefix obj-$(ARCH)/host/,$(FLITE_SRC:.c=.o) $(OUR_SRC:.c=.o) $(ASM_SRC:.S=.o) test/host_test.o)

.PHONY: all
all: bin-$(ARCH)/libspeech.a

bin-$(ARCH)/libspeech.a: $(KOBJ)
	@mkdir -p bin-$(ARCH)
	@rm -f $@
	@echo "Packing the speech engine into $@"
	@$(AR) rcs $@ $(KOBJ)

obj-$(ARCH)/kernel/flite/%.o: flite/%.c GNUmakefile
	mkdir -p "$(dir $@)"
	$(CC) $(KERNEL_FLAGS) $(FLITE_WARNINGS) $(INCLUDES) -c $< -o $@

obj-$(ARCH)/kernel/%.o: %.c GNUmakefile
	mkdir -p "$(dir $@)"
	$(CC) $(KERNEL_FLAGS) $(OUR_WARNINGS) $(INCLUDES) -c $< -o $@

obj-$(ARCH)/kernel/%.o: %.S GNUmakefile
	mkdir -p "$(dir $@)"
	$(CC) $(KERNEL_FLAGS) -c $< -o $@

.PHONY: host-test
host-test: bin-$(ARCH)/host_test

bin-$(ARCH)/host_test: $(HOBJ)
	mkdir -p bin-$(ARCH)
	$(CC) -static -nostdlib -no-pie $(HOBJ) -o $@

obj-$(ARCH)/host/flite/%.o: flite/%.c GNUmakefile
	mkdir -p "$(dir $@)"
	$(CC) $(HOST_FLAGS) $(FLITE_WARNINGS) $(INCLUDES) -c $< -o $@

obj-$(ARCH)/host/%.o: %.c GNUmakefile
	mkdir -p "$(dir $@)"
	$(CC) $(HOST_FLAGS) $(OUR_WARNINGS) $(INCLUDES) -c $< -o $@

obj-$(ARCH)/host/%.o: %.S GNUmakefile
	mkdir -p "$(dir $@)"
	$(CC) $(HOST_FLAGS) -c $< -o $@

.PHONY: clean
clean:
	rm -rf obj-* bin-*
