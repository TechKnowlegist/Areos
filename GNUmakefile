# Nuke built-in rules.
.SUFFIXES:

# Delete the target of a failed recipe.
.DELETE_ON_ERROR:

.DEFAULT_GOAL := all

# Target architecture to build for. Default to x86_64.
#   make                 an AREOS for PCs
#   make ARCH=aarch64    an AREOS for ARM (like Snapdragon laptops)
ARCH := x86_64

# Building for a different kind of processor than this computer's needs a
# "cross compiler". On Ubuntu: sudo apt install gcc-aarch64-linux-gnu
override THIS_COMPUTER := $(patsubst arm64,aarch64,$(shell uname -m))
TOOLCHAIN_PREFIX := $(if $(filter $(ARCH),$(THIS_COMPUTER)),,$(ARCH)-linux-gnu-)
override BUILD_FOR := ARCH=$(ARCH) TOOLCHAIN_PREFIX=$(TOOLCHAIN_PREFIX)

# Default user QEMU flags. These are appended to the QEMU command calls.
QEMUFLAGS := -m 2G -serial stdio -rtc base=localtime

# Sound, so AREOS can talk: an AC'97 sound card, played through the first
# sound system this QEMU knows (PulseAudio works on Windows with WSL).
# Pick one yourself with, for example: make run-bios AUDIO=alsa
override QEMU_AUDIO_DRIVERS := $(shell qemu-system-$(ARCH) -audiodev help 2>/dev/null)
AUDIO := $(firstword $(foreach d,pa pipewire sdl coreaudio dsound alsa oss,$(filter $(d),$(QEMU_AUDIO_DRIVERS))))
ifneq ($(AUDIO),)
    QEMUFLAGS += -audiodev $(AUDIO),id=sound -device AC97,audiodev=sound
endif

# One pointer, not two: AREOS draws its own mouse pointer, so hide the
# window's (Windows') pointer while it is over the AREOS screen.
# Turn this off with: make run-bios HIDE_HOST_POINTER=no
HIDE_HOST_POINTER := yes
override QEMU_DISPLAYS := $(shell qemu-system-$(ARCH) -display help 2>/dev/null)
ifeq ($(HIDE_HOST_POINTER),yes)
    ifneq ($(filter gtk,$(QEMU_DISPLAYS)),)
        QEMUFLAGS += -display gtk,show-cursor=off
    else ifneq ($(filter sdl,$(QEMU_DISPLAYS)),)
        QEMUFLAGS += -display sdl,show-cursor=off
    endif
endif

# A disk, where your AREOS files and settings live. It's an ordinary file,
# made the first time; delete it to start fresh.
DISK := areos-disk.img
QEMUFLAGS += -drive if=none,id=disk,format=raw,file=$(DISK) -device virtio-blk-pci,drive=disk
$(DISK):
	truncate -s 512M $@
run run-hdd run-bios run-hdd-bios: | $(DISK)

# A network card (Intel e1000), connected to the internet through your
# computer's own connection.
QEMUFLAGS += -nic user,model=e1000

# Internal architecture specific variables that should not be changed by the
# user. x86_64 images get an MBR, the most portable form for BIOS and UEFI.
override XORRISO_BIOS_FLAGS :=
override SGDISK_MBR_FLAGS :=
ifeq ($(ARCH),x86_64)
    override QEMU_MACHINE_FLAGS := \
        -M q35
    override LIMINE_EFI := BOOTX64.EFI BOOTIA32.EFI
    override XORRISO_BIOS_FLAGS := \
        -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table
    override SGDISK_MBR_FLAGS := -m 1
else
    ifeq ($(ARCH),aarch64)
        # On an ARM Linux computer with KVM, run on the real processor.
        ifeq ($(ARCH)-$(shell test -w /dev/kvm && echo kvm),$(THIS_COMPUTER)-kvm)
            override QEMU_CPU := host
            override QEMU_VIRT := virt,gic-version=host -accel kvm
        else
            override QEMU_CPU := max
            override QEMU_VIRT := virt,gic-version=3
        endif
        # AREOS uses the virtio keyboard and mouse; the USB keyboard is for
        # the boot menu, which only knows that kind.
        override QEMU_INPUT := -device virtio-keyboard-pci -device virtio-tablet-pci
        override LIMINE_EFI := BOOTAA64.EFI
    endif
    ifeq ($(ARCH),riscv64)
        override QEMU_CPU := rv64
        override LIMINE_EFI := BOOTRISCV64.EFI
    endif
    ifeq ($(ARCH),loongarch64)
        override QEMU_CPU := la464
        override LIMINE_EFI := BOOTLOONGARCH64.EFI
    endif
    override QEMU_VIRT ?= virt
    override QEMU_INPUT ?= -device usb-tablet
    override QEMU_MACHINE_FLAGS := \
        -M $(QEMU_VIRT) \
        -cpu $(QEMU_CPU) \
        -device ramfb \
        -device qemu-xhci \
        -device usb-kbd \
        $(QEMU_INPUT)
endif
override QEMU_UEFI_FLAGS := \
    -drive if=pflash,unit=0,format=raw,file=edk2-ovmf-bins/ovmf-code-$(ARCH).fd,readonly=on

override IMAGE_NAME := areos-$(ARCH)

# User controllable size of the HDD image, in MiB.
HDD_SIZE := 64

# Internal HDD geometry that should not be changed by the user. Older mtools
# require one; 64 heads of 32 sectors make a cylinder exactly 1 MiB in size.
override HDD_HEADS := 64
override HDD_SECTORS_PER_TRACK := 32
override HDD_CYLINDER_SECTORS := $(shell echo $$(( $(HDD_HEADS) * $(HDD_SECTORS_PER_TRACK) )))

# Internal HDD partition layout that should not be changed by the user. sgdisk
# lays the partition out as GPT, even where it then converts the table to MBR,
# so the first and last cylinders are left to the GPT structures.
override HDD_PART_START := $(HDD_CYLINDER_SECTORS)
override HDD_PART_SECTORS := $(shell echo $$(( ($(HDD_SIZE) - 2) * $(HDD_CYLINDER_SECTORS) )))
override HDD_PART_END := $(shell echo $$(( $(HDD_PART_START) + $(HDD_PART_SECTORS) - 1 )))
override HDD_PART_OFFSET := $(shell echo $$(( $(HDD_PART_START) * 512 )))

# Toolchain for building the 'limine' executable for the host.
HOST_CC := cc
HOST_CFLAGS := -g -O2 -pipe
HOST_CPPFLAGS :=
HOST_LDFLAGS :=
HOST_LIBS :=

.PHONY: all
all: $(IMAGE_NAME).iso

.PHONY: all-hdd
all-hdd: $(IMAGE_NAME).hdd

.PHONY: run
run: edk2-ovmf-bins $(IMAGE_NAME).iso
	qemu-system-$(ARCH) \
		$(QEMU_MACHINE_FLAGS) \
		$(QEMU_UEFI_FLAGS) \
		-cdrom $(IMAGE_NAME).iso \
		$(QEMUFLAGS)

.PHONY: run-hdd
run-hdd: edk2-ovmf-bins $(IMAGE_NAME).hdd
	qemu-system-$(ARCH) \
		$(QEMU_MACHINE_FLAGS) \
		$(QEMU_UEFI_FLAGS) \
		-hda $(IMAGE_NAME).hdd \
		$(QEMUFLAGS)

ifeq ($(ARCH),x86_64)
.PHONY: run-bios
run-bios: $(IMAGE_NAME).iso
	qemu-system-$(ARCH) \
		$(QEMU_MACHINE_FLAGS) \
		-cdrom $(IMAGE_NAME).iso \
		-boot d \
		$(QEMUFLAGS)

.PHONY: run-hdd-bios
run-hdd-bios: $(IMAGE_NAME).hdd
	qemu-system-$(ARCH) \
		$(QEMU_MACHINE_FLAGS) \
		-hda $(IMAGE_NAME).hdd \
		$(QEMUFLAGS)
endif

.INTERMEDIATE: edk2-ovmf-bins.tar.gz
edk2-ovmf-bins.tar.gz:
	curl -fL -o $@ https://github.com/osdev0/edk2-ovmf-stable-bins/releases/latest/download/edk2-ovmf-bins.tar.gz

edk2-ovmf-bins: edk2-ovmf-bins.tar.gz
	rm -rf edk2-ovmf-bins
	gunzip < edk2-ovmf-bins.tar.gz | tar -xf -

.INTERMEDIATE: limine-binary.tar.gz
limine-binary.tar.gz:
	curl -fL -o $@ https://github.com/Limine-Bootloader/Limine/releases/latest/download/limine-binary.tar.gz

limine-binary/limine: limine-binary.tar.gz
	rm -rf limine-binary
	gunzip < limine-binary.tar.gz | tar -xf -
	$(MAKE) -C limine-binary \
		CC="$(HOST_CC)" \
		CFLAGS="$(HOST_CFLAGS)" \
		CPPFLAGS="$(HOST_CPPFLAGS)" \
		LDFLAGS="$(HOST_LDFLAGS)" \
		LIBS="$(HOST_LIBS)"

kernel/.deps-obtained:
	./kernel/get-deps

# The speech engine (Flite), built on its own because it needs floating
# point maths; the kernel links it in.
.PHONY: speech
speech: kernel/.deps-obtained
	$(MAKE) -C speech $(BUILD_FOR)

.PHONY: kernel
kernel: kernel/.deps-obtained speech
	$(MAKE) -C kernel $(BUILD_FOR)

# The AREOS apps (.arx programs), built from the apps/ folder.
.PHONY: apps
apps:
	$(MAKE) -C apps $(BUILD_FOR)

$(IMAGE_NAME).iso: limine-binary/limine kernel apps
	rm -rf iso_root
	mkdir -p iso_root/boot
	cp kernel/bin-$(ARCH)/kernel iso_root/boot/
	mkdir -p iso_root/boot/limine
	cp limine.conf limine-binary/limine-uefi-cd.bin iso_root/boot/limine/
	# Put the apps on the disc, and tell Limine to load each one for AREOS.
	mkdir -p iso_root/apps
	cp apps/bin-$(ARCH)/*.arx iso_root/apps/
	cp apps/doom/data/freedoom1.wad apps/doom/data/freedoom-licence.txt iso_root/apps/
	# Each boot menu entry needs its own list of apps, so add them after
	# every "path:" line.
	for app in apps/doom/data/freedoom1.wad $$(ls -r apps/bin-$(ARCH)/*.arx); do \
		sed -i "/^    path: /a\\    module_path: boot():/apps/$$(basename $$app)" iso_root/boot/limine/limine.conf; \
	done
ifeq ($(ARCH),x86_64)
	cp limine-binary/limine-bios.sys limine-binary/limine-bios-cd.bin iso_root/boot/limine/
endif
	mkdir -p iso_root/EFI/BOOT
	cp $(addprefix limine-binary/,$(LIMINE_EFI)) iso_root/EFI/BOOT/
	xorriso -as mkisofs -R -r -J $(XORRISO_BIOS_FLAGS) \
		-hfsplus -apm-block-size 2048 \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		iso_root -o $(IMAGE_NAME).iso
ifeq ($(ARCH),x86_64)
	./limine-binary/limine bios-install $(IMAGE_NAME).iso
endif
	rm -rf iso_root

$(IMAGE_NAME).hdd: limine-binary/limine kernel
	rm -f $(IMAGE_NAME).hdd
	dd if=/dev/null bs=1024k seek=$(HDD_SIZE) of=$(IMAGE_NAME).hdd
	PATH=$$PATH:/usr/sbin:/sbin sgdisk $(IMAGE_NAME).hdd -n 1:$(HDD_PART_START):$(HDD_PART_END) -t 1:ef00 $(SGDISK_MBR_FLAGS)
ifeq ($(ARCH),x86_64)
	./limine-binary/limine bios-install $(IMAGE_NAME).hdd
endif
	mformat -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) -T $(HDD_PART_SECTORS) -h $(HDD_HEADS) -s $(HDD_SECTORS_PER_TRACK) ::
	mmd -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) ::/EFI ::/EFI/BOOT ::/boot ::/boot/limine
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) kernel/bin-$(ARCH)/kernel ::/boot
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) limine.conf ::/boot/limine
ifeq ($(ARCH),x86_64)
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) limine-binary/limine-bios.sys ::/boot/limine
endif
	mcopy -i $(IMAGE_NAME).hdd@@$(HDD_PART_OFFSET) $(addprefix limine-binary/,$(LIMINE_EFI)) ::/EFI/BOOT

.PHONY: clean
clean:
	$(MAKE) -C kernel clean
	$(MAKE) -C speech clean
	$(MAKE) -C apps clean
	rm -rf iso_root $(IMAGE_NAME).iso $(IMAGE_NAME).hdd

.PHONY: distclean
distclean:
	$(MAKE) -C kernel distclean
	$(MAKE) -C speech clean
	$(MAKE) -C apps clean
	rm -rf iso_root *.iso *.hdd limine-binary limine-binary.tar.gz edk2-ovmf-bins edk2-ovmf-bins.tar.gz
