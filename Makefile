TOOLCHAIN ?= auto

ifeq ($(TOOLCHAIN),auto)
  ifneq ($(shell command -v clang 2>/dev/null),)
    TOOLCHAIN := clang
  else ifneq ($(shell command -v riscv64-unknown-elf-gcc 2>/dev/null),)
    TOOLCHAIN := gnu-elf
  else ifneq ($(shell command -v riscv64-linux-gnu-gcc 2>/dev/null),)
    TOOLCHAIN := gnu-linux
  else
    $(error 未找到工具链：请安装 clang+lld 或 gcc-riscv64-linux-gnu)
  endif
endif

ifeq ($(TOOLCHAIN),clang)
  CC      := clang
  TARGET  := --target=riscv64-unknown-elf -march=rv64gc -mabi=lp64d -mcmodel=medany
  PIE_C   :=
  PIE_LD  :=
  LDFUSE  := -fuse-ld=lld
  OBJCOPY := llvm-objcopy
else ifeq ($(TOOLCHAIN),gnu-elf)
  CC      := riscv64-unknown-elf-gcc
  TARGET  := -march=rv64gc -mabi=lp64d -mcmodel=medany
  PIE_C   := -fno-pie -fno-pic
  PIE_LD  := -no-pie
  LDFUSE  :=
  OBJCOPY := riscv64-unknown-elf-objcopy
else
  CC      := riscv64-linux-gnu-gcc
  TARGET  := -march=rv64gc -mabi=lp64d -mcmodel=medany
  PIE_C   := -fno-pie -fno-pic
  PIE_LD  := -no-pie
  LDFUSE  :=
  OBJCOPY := riscv64-linux-gnu-objcopy
endif

CFLAGS  = $(TARGET) $(PIE_C) -std=c11 -O2 -Wall -Wextra -ffreestanding -nostdlib -fno-asynchronous-unwind-tables -Iinclude -Ithird_party/lwext4/include -Ithird_party/lwext4_port/include
LDFLAGS = $(TARGET) $(PIE_LD) -nostdlib $(LDFUSE) -Wl,-Tkernel.ld -Wl,--build-id=none -Wl,-Map=build/kernel.map

LWEXT4_CFLAGS = $(TARGET) $(PIE_C) -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare -Wno-missing-field-initializers -ffreestanding -nostdlib -fno-asynchronous-unwind-tables -Ithird_party/lwext4/include -Ithird_party/lwext4_port/include -Iinclude

USER_CFLAGS  = $(TARGET) $(PIE_C) -std=c11 -O2 -Wall -Wextra -ffreestanding -nostdlib -fno-asynchronous-unwind-tables -Iuser
USER_LDFLAGS = $(TARGET) $(PIE_LD) -nostdlib $(LDFUSE) -Wl,-Tuser/user.ld -Wl,--build-id=none -Wl,-z,max-page-size=4096

USER_RT_SRCS = user/crt0.S user/user_sys.S
USER_RT_OBJS = $(patsubst user/%.S,build/user/%.o,$(USER_RT_SRCS))

USER_APPS    = initproc hello_exec
USER_ELFS    = $(patsubst %,build/user/%.elf,$(USER_APPS))

MEM       ?= 128M
SMP       ?= 2
FS        ?= fs.img
DISK      ?= disk.img
QEMUDEBUG ?=

QEMU      = qemu-system-riscv64
QEMUOPTS  = -machine virt -kernel kernel-rv -m $(MEM) -nographic -smp $(SMP) -bios default \
            -drive file=$(FS),if=none,format=raw,id=x0 \
            -device virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0 -no-reboot \
            -device virtio-net-device,netdev=net -netdev user,id=net \
            -rtc base=utc \
            -drive file=$(DISK),if=none,format=raw,id=x1 \
            -device virtio-blk-device,drive=x1,bus=virtio-mmio-bus.1 \
            $(QEMUDEBUG)

C_SRCS = $(wildcard kernel/*.c)
S_SRCS = $(wildcard kernel/*.S)
LWEXT4_SRCS = $(wildcard third_party/lwext4/src/*.c)
LWEXT4_PORT_SRCS = third_party/lwext4_port/lwext4_port.c
LWEXT4_OBJS = $(patsubst third_party/lwext4/src/%.c,build/lwext4/%.o,$(LWEXT4_SRCS)) \
              $(patsubst third_party/lwext4_port/%.c,build/lwext4/%.o,$(LWEXT4_PORT_SRCS))
OBJS   = $(patsubst kernel/%.c,build/%.o,$(C_SRCS)) $(patsubst kernel/%.S,build/%.o,$(S_SRCS)) $(LWEXT4_OBJS)

.PHONY: all run bin clean toolchain-info

all: kernel-rv

kernel-rv: $(OBJS) kernel.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

build/%.o: kernel/%.c | build
	$(CC) $(CFLAGS) -c -o $@ $<

build/%.o: kernel/%.S | build
	$(CC) $(TARGET) $(PIE_C) -Iinclude -c -o $@ $<

build/user:
	mkdir -p build/user

build/user/%.o: user/%.S | build/user
	$(CC) $(TARGET) $(PIE_C) -Iuser -c -o $@ $<

build/user/%.o: user/%.c | build/user
	$(CC) $(USER_CFLAGS) -c -o $@ $<

build/user/%.elf: build/user/%.o $(USER_RT_OBJS) user/user.ld
	$(CC) $(USER_LDFLAGS) -o $@ $< $(USER_RT_OBJS)

build/user_test.o: kernel/user_test.S $(USER_ELFS) | build

build/lwext4:
	mkdir -p build/lwext4

build/lwext4/%.o: third_party/lwext4/src/%.c | build/lwext4
	$(CC) $(LWEXT4_CFLAGS) -c -o $@ $<

build/lwext4/%.o: third_party/lwext4_port/%.c | build/lwext4
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

fs.img:
	dd if=/dev/zero of=$@ bs=1M count=16
	mkfs.ext4 -q -F $@

disk.img:
	dd if=/dev/zero of=$@ bs=1M count=16

run: kernel-rv $(FS) $(DISK)
	$(QEMU) $(QEMUOPTS)

bin: kernel-rv
	$(OBJCOPY) -O binary kernel-rv kernel.bin

toolchain-info:
	@echo TOOLCHAIN=$(TOOLCHAIN) CC=$(CC)

clean:
	rm -rf build kernel-rv kernel.bin
