# apps/GNUmakefile - builds the AREOS apps into .arx files.
#
# To add an app: write apps/yourapp.c, then add "yourapp" to one of the
# two lists below. A bigger app can be a folder instead (apps/yourapp/
# full of .c files): add it to FOLDER_APPS as well.
#   ELF_APPS:    .arx with ELF inside (the standard format)
#   NATIVE_APPS: .arx in the native AREOS format (packed by tools/arxpack)

ELF_APPS    := hello oops starfield desktop jstest doom
NATIVE_APPS := countdown
FOLDER_APPS := desktop

# Which processor to build for: x86_64 or aarch64 (ARM).
ARCH := x86_64
TOOLCHAIN_PREFIX :=
BIN := bin-$(ARCH)

CC      := $(TOOLCHAIN_PREFIX)$(if $(TOOLCHAIN_PREFIX),gcc,cc)
AR      := $(TOOLCHAIN_PREFIX)ar
HOST_CC := cc

# Programs run with no C library and no operating system extras, so tell
# the compiler not to assume any. On PCs floating point stays off for now.
ifeq ($(ARCH),aarch64)
ARCH_FLAGS    := -march=armv8-a -mno-outline-atomics
JS_ARCH_FLAGS := $(ARCH_FLAGS)
else
ARCH_FLAGS    := -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -mno-80387 -fcf-protection=none
JS_ARCH_FLAGS := -mno-red-zone -fcf-protection=none
endif
CFLAGS := -O2 -pipe -Wall -Wextra -std=gnu11 -ffreestanding -fno-builtin \
          -fno-stack-protector -fno-stack-check -fno-PIC -fno-pie \
          $(ARCH_FLAGS) -fno-stack-clash-protection \
          -ffunction-sections -fdata-sections -I include
LDFLAGS := -nostdlib -static -no-pie -Wl,-T,lib/app.ld -Wl,--build-id=none -Wl,--gc-sections \
           -Wl,-z,max-page-size=0x1000 -Wl,-z,noexecstack

LIB := $(BIN)/start.o $(BIN)/memory.o $(BIN)/font.o $(BIN)/gui.o

.DEFAULT_GOAL := all

# BearSSL (bearssl.org): the TLS code the browser uses for https. Built into
# a library; only the parts the browser actually uses end up in the app.
BEARSSL_SRCS := $(wildcard bearssl/src/*/*.c) $(wildcard bearssl/src/*.c)
BEARSSL_OBJS := $(patsubst bearssl/src/%.c,$(BIN)/bearssl/%.o,$(BEARSSL_SRCS))
BEARSSL_LIB  := $(BIN)/libbearssl.a

$(BIN)/bearssl/%.o: bearssl/src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -w -I bearssl/inc -I bearssl/src -c $< -o $@

$(BEARSSL_LIB): $(BEARSSL_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

# QuickJS (bellard.org/quickjs): the JavaScript engine the browser uses. It
# needs floating point, so it is built without the -mno-sse flags, along with
# a small C library (js/libc) and AREOS's glue (js/jshost.c).
JSFLAGS := -O2 -pipe -std=gnu11 -ffreestanding -fno-builtin -fno-stack-protector \
           -fno-stack-check -fno-PIC -fno-pie $(JS_ARCH_FLAGS) \
           -fno-stack-clash-protection -fno-math-errno -ffunction-sections -fdata-sections \
           -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -w -DAREOS -D_GNU_SOURCE \
           -DCONFIG_VERSION='"2025-04-26"' -I js/include -I js -I js/libc -I include
JS_SRCS := $(wildcard js/*.c) $(wildcard js/libc/*.c) $(wildcard js/libc/$(ARCH)/*.c)
MUSL_SRCS := $(wildcard js/libc/$(ARCH)/musl/*.c)
JS_OBJS := $(patsubst js/%.c,$(BIN)/js/%.o,$(JS_SRCS) $(MUSL_SRCS)) $(BIN)/js/libc/setjmp-$(ARCH).o $(BIN)/js/jsprelude.o
JS_LIB  := $(BIN)/libquickjs.a

$(BIN)/js/%.o: js/%.c $(wildcard js/*.h) $(wildcard js/libc/*.h) $(wildcard js/include/*.h) include/areos.h
	mkdir -p $(dir $@)
	$(CC) $(JSFLAGS) -c $< -o $@

$(BIN)/js/libc/setjmp-$(ARCH).o: js/libc/setjmp-$(ARCH).S
	mkdir -p $(dir $@)
	$(CC) -c $< -o $@

# The ARM maths functions, from musl.
$(BIN)/js/libc/$(ARCH)/musl/%.o: js/libc/$(ARCH)/musl/%.c
	mkdir -p $(dir $@)
	$(CC) $(JSFLAGS) -I js/libc/$(ARCH)/musl -include areos_math.h -c $< -o $@

# The page-environment script, joined from its parts and built into the program.
$(BIN)/js/prelude.js: $(wildcard js/prelude/*.js) js/prelude/build.sh
	mkdir -p $(BIN)/js
	sh js/prelude/build.sh $(abspath $@)

$(BIN)/js/jsprelude.o: js/jsprelude.S $(BIN)/js/prelude.js
	mkdir -p $(BIN)/js
	$(CC) -Wa,-I$(BIN) -c $< -o $@

$(JS_LIB): $(JS_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

# Keep in-between files (.o, .elf) so rebuilds are quick.
.SECONDARY:
ARXPACK := ../tools/bin/arxpack

.PHONY: all
all: $(addprefix $(BIN)/,$(addsuffix .arx,$(ELF_APPS) $(NATIVE_APPS)))

$(BIN)/%.o: lib/%.c include/areos.h include/gui.h include/font.h
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN)/%.app.o: %.c include/areos.h include/gui.h
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -I . -c $< -o $@

$(BIN)/%.elf: $(BIN)/%.app.o $(LIB) lib/app.ld
	$(CC) $(CFLAGS) $(LDFLAGS) $< $(LIB) -o $@

# jstest uses the JavaScript engine.
$(BIN)/jstest.elf: $(BIN)/jstest.app.o $(LIB) $(JS_LIB) lib/app.ld
	$(CC) $(CFLAGS) $(LDFLAGS) $< $(LIB) $(JS_LIB) -lgcc -o $@

# Folder apps: every .c file in apps/name/ is built and linked together.
define FOLDER_APP_RULES
$(BIN)/$(1).elf: $$(patsubst $(1)/%.c,$(BIN)/$(1)/%.o,$$(wildcard $(1)/*.c)) $$(EXTRA_OBJS_$(1)) $$(LIB) $$(BEARSSL_LIB) $$(JS_LIB) lib/app.ld
	$$(CC) $$(CFLAGS) $$(LDFLAGS) $$(filter %.o,$$^) $$(BEARSSL_LIB) $$(JS_LIB) -lgcc -o $$@

$(BIN)/$(1)/%.o: $(1)/%.c $$(wildcard $(1)/*.h) $$(wildcard $(1)/*.inc) include/areos.h include/gui.h
	mkdir -p $(BIN)/$(1)
	$$(CC) $$(CFLAGS) -I $(1) -I bearssl/inc -I js -c $$< -o $$@
endef
# The desktop's web engine: a few files need floating point (TrueType fonts,
# the newer CSS color spaces), so they are built like QuickJS, without the
# -mno-sse flags. The fonts themselves are built in as data (fonts.S).
EXTRA_OBJS_desktop := $(BIN)/desktop/fonts.o
FLOAT_OBJS_desktop := $(BIN)/desktop/font_ttf.o $(BIN)/desktop/web_color_f.o $(BIN)/desktop/svg.o
$(FLOAT_OBJS_desktop): $(BIN)/desktop/%.o: desktop/%.c $(wildcard desktop/*.h) include/areos.h
	mkdir -p $(BIN)/desktop
	$(CC) $(JSFLAGS) -I desktop -c $< -o $@
$(BIN)/desktop/fonts.o: desktop/fonts.S $(wildcard desktop/fonts/*.ttf)
	mkdir -p $(BIN)/desktop
	$(CC) -c $< -o $@

$(foreach app,$(FOLDER_APPS),$(eval $(call FOLDER_APP_RULES,$(app))))

# Doom: its engine, music player and sound live in doom/ (see doom/README.md).
# It's other people's code, so it's built quietly, with its own small C library.
DOOM_FLAGS := $(JSFLAGS) -fno-strict-aliasing -fcommon -DFEATURE_SOUND \
              -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DNORMALUNIX \
              -DHAVE_INTTYPES_H -isystem ../kernel/freestanding-c-hdrs/include
DOOM_INCLUDES := -include doom/music/newer_doom.h -I doom/libc -I doom/engine -I doom/music -I include
DOOM_SRCS := $(wildcard doom/*.c doom/engine/*.c doom/music/*.c doom/libc/*.c)
DOOM_OBJS := $(patsubst %.c,$(BIN)/%.o,$(DOOM_SRCS)) $(BIN)/doom/shared/clib.o $(BIN)/doom/shared/malloc.o
# Text handling and memory are shared with the JavaScript engine, minus its printing.
DOOM_RENAMES := $(foreach f,printf fprintf fputs fputc putc putchar fwrite fflush stdin stdout stderr exit abort,-D$(f)=unused_$(f))

$(BIN)/doom/%.o: doom/%.c $(wildcard doom/*/*.h) include/areos.h
	mkdir -p $(dir $@)
	$(CC) $(DOOM_INCLUDES) $(DOOM_FLAGS) -c $< -o $@
$(BIN)/doom/shared/%.o: js/libc/%.c
	mkdir -p $(dir $@)
	$(CC) $(JSFLAGS) $(DOOM_RENAMES) -c $< -o $@
$(BIN)/doom.elf: $(DOOM_OBJS) $(LIB) lib/app.ld
	$(CC) $(CFLAGS) $(LDFLAGS) $(DOOM_OBJS) $(LIB) -lgcc -o $@

# ELF-inside apps: the ELF file simply gets the .arx name.
$(addprefix $(BIN)/,$(addsuffix .arx,$(ELF_APPS))): $(BIN)/%.arx: $(BIN)/%.elf
	cp $< $@

# Native apps: repacked by arxpack.
$(addprefix $(BIN)/,$(addsuffix .arx,$(NATIVE_APPS))): $(BIN)/%.arx: $(BIN)/%.elf $(ARXPACK)
	$(ARXPACK) $< $@

$(ARXPACK): ../tools/arxpack.c
	mkdir -p ../tools/bin
	$(HOST_CC) -O2 -Wall -Wextra $< -o $@

# The game itself: Freedoom, free levels and monsters for Doom's engine. It's
# big, so it's downloaded once and not kept in the repository.
FREEDOOM := 0.13.0
FREEDOOM_SUM := 3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59
all: doom/data/freedoom1.wad
doom/data/freedoom1.wad:
	mkdir -p doom/data
	curl -fL -o doom/data/freedoom.zip https://github.com/freedoom/freedoom/releases/download/v$(FREEDOOM)/freedoom-$(FREEDOOM).zip
	echo "$(FREEDOOM_SUM)  doom/data/freedoom.zip" | sha256sum -c -
	unzip -p doom/data/freedoom.zip freedoom-$(FREEDOOM)/COPYING.txt > doom/data/freedoom-licence.txt
	unzip -p doom/data/freedoom.zip freedoom-$(FREEDOOM)/freedoom1.wad > $@
	rm doom/data/freedoom.zip

.PHONY: clean
clean:
	rm -rf bin-* ../tools/bin
