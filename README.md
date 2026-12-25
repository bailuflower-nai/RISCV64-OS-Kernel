# RISCV64-OS-Kernel

> **项目状态**：Active Development（持续迭代中）。核心内存管理、进程调度、中断异常、VirtIO + Ext4 文件系统、ELF 加载与 70 个 Linux 兼容系统调用已完成，可运行全国大学生计算机系统能力大赛 OS 内核实现赛 `basic` 等基础测例集，正在进一步完善动态链接、多核并发与高级测例兼容。

一个基于 **C11 与 RISC-V 64 汇编**（原创内核代码约 **7,200 行**）在 **QEMU `virt`** 平台上从零构建的类 Unix 宏内核操作系统（全国大学生计算机系统能力大赛操作系统内核实现赛参赛项目）。

---

## 核心架构与已实现模块

```mermaid
flowchart TB
    U[用户态程序<br/>initproc / OS 大赛测例 / BusyBox / Lua] --> SC[系统调用接口层<br/>70 个 Linux RISC-V64 兼容 Syscalls]
    SC --> PM[进程与调度子系统<br/>PCB / 抢占式调度 / fork·clone·execve / 信号 / 管道]
    SC --> MM[虚拟内存子系统<br/>Sv39 三级页表 / PMM / 内核堆 / VMA·mmap·brk]
    SC --> FS[存储与文件系统<br/>VFS / Pseudo-VFS / Ext4 lwext4 移植 / Pipe]
    PM --> ELF[ELF64 加载器<br/>ET_EXEC · ET_DYN PIE · PT_INTERP · Shebang]
    PM --> TRAP[中断与异常处理<br/>双栈 Trap / FPU 上下文惰性保存 / PLIC / SBI Timer]
    FS --> BLK[VirtIO-MMIO 块设备驱动]
    TRAP --> HW[OpenSBI / QEMU virt RISC-V 64 硬件抽象<br/>SBI · NS16550A UART · VirtIO]
    BLK --> HW
    MM --> HW
```

### 1. 启动与虚拟内存管理
- **OpenSBI 引导与高半核映射（`kernel/boot.S`、`kernel/boot_init_pagetable.c`、`kernel.ld`）**：启用 Sv39 分页模式，构建内核高地址映射与独立用户地址空间。
- **物理与虚拟内存管理（`kernel/kernel_page_table.c`、`kernel/kernel_heap.c`）**：实现物理页帧分配器（PMM）、Sv39 三级页表遍历与映射/释放、内核动态堆分配器。
- **用户态 VMA 映射（`kernel/process_control_block.c`）**：支持进程 `brk` 堆扩展及 `mmap`、`munmap`、`mprotect` 内存区域管理，支持匿名映射与文件映射。

### 2. 中断、异常与浮点上下文
- **双栈 Trap 机制（`kernel/handler.S`、`kernel/trap.c`）**：用户态与内核态独立栈切换，完整保存与恢复通用寄存器及控制状态寄存器（`sepc`/`sstatus`/`scause`/`stval`）。
- **FPU 上下文管理**：依据 `sstatus.FS` 状态位按需保存和恢复 `f0–f31` 与 `fcsr` 浮点状态。
- **平台外设驱动（`kernel/SBI.c`、`kernel/UART.c`、`kernel/kernel_plic.c`、`kernel/kernel_timer.c`）**：封装 SBI 调用、NS16550A 串口控制台、PLIC 中断控制器与时钟中断。

### 3. 进程调度、ELF 加载与信号
- **进程与调度（`kernel/process_control_block.c`、`kernel/switch.S`）**：支持抢占式轮转调度、睡眠/唤醒队列、`fork`/`clone`/`wait4`/`exit`/`exit_group`/`sched_yield`。
- **ELF64 加载与执行（`kernel/elf_loader.c`、`kernel/execve_block.c`）**：支持静态 ELF（`ET_EXEC`）、位置无关可执行文件（`ET_DYN`）、动态链接解释器（`PT_INTERP`）解析、`auxv` 构造以及 `#!` 脚本执行。
- **进程间通信与信号（`kernel/pipe.c`、`kernel/sys_call.c`）**：实现匿名管道（`pipe2`）、文件描述符复制（`dup`/`dup3`）及 POSIX 信号机制（`rt_sigaction`、`rt_sigprocmask`、`rt_sigreturn`、`rt_sigtimedwait`、`kill`）。

### 4. 存储驱动与文件系统
- **VirtIO-MMIO 块设备驱动（`kernel/kernel_virtio.c`、`include/virtio_mmio.h`）**：实现 QEMU `virt` 平台下 VirtIO 块设备的初始化与扇区读写。
- **VFS 与 Ext4 文件系统（`kernel/vfs.c`、`kernel/ext4_vfs.c`、`kernel/pseudo_vfs.c`）**：构建统一虚拟文件系统抽象，集成并移植 [`lwext4`](third_party/lwext4)（适配层见 `third_party/lwext4_port/lwext4_port.c`）支持真实 Ext4 磁盘镜像读写，并实现 `/proc`、`/dev` 等伪文件系统节点。

### 5. Linux 兼容系统调用（70 个）
已在 `kernel/sys_call.c` 中实现 70 个 Linux RISC-V 64 ABI 兼容系统调用，涵盖：
- **进程与调度**：`clone`、`execve`、`exit`、`exit_group`、`wait4`、`getpid`、`getppid`、`gettid`、`sched_yield`、`setsid`、`set_tid_address`、`set_robust_list`、`prlimit64`、`getuid`/`geteuid`/`getgid`/`getegid`/`setuid`/`setgid`
- **内存管理**：`brk`、`mmap`、`munmap`、`mprotect`、`madvise`
- **文件与 I/O**：`openat`、`close`、`read`、`write`、`readv`、`writev`、`pread64`、`pwrite64`、`lseek`、`fstat`、`newfstatat`、`faccessat`、`getdents64`、`getcwd`、`chdir`、`mkdirat`、`unlinkat`、`renameat2`、`readlinkat`、`utimensat`、`ftruncate`、`dup`、`dup3`、`pipe2`、`fcntl`、`ioctl`、`sendfile`、`ppoll`、`mount`、`umount2`、`statfs`、`fstatfs`
- **时间、信号与系统信息**：`gettimeofday`、`clock_gettime`、`nanosleep`、`clock_nanosleep`、`times`、`uname`、`sysinfo`、`syslog`、`getrandom`、`rt_sigaction`、`rt_sigprocmask`、`rt_sigreturn`、`rt_sigtimedwait`、`kill`

---

## 目录结构

```text
.
├── Makefile                    # 构建与 QEMU 运行脚本（自动探测 clang / riscv64-gcc）
├── kernel.ld                   # RISC-V 64 内核链接脚本
├── include/                    # 内核核心数据结构与子系统头文件
├── kernel/                     # 内核核心实现（启动、页表、堆、Trap、调度、ELF、VFS、VirtIO、70 个 Syscall）
├── user/                       # 内置用户态测试与初始进程（initproc、hello_exec、crt0、user_sys）
└── third_party/
    ├── lwext4/                 # 第三方轻量级 Ext4 文件系统库
    └── lwext4_port/            # 面向本内核 VirtIO 块设备的 lwext4 移植层
```

---

## 编译与运行

### 环境依赖
- **交叉编译工具链**（任选其一，Makefile 自动检测）：
  - `clang` + `lld`（推荐，支持 `--target=riscv64-unknown-elf`）
  - 或 `riscv64-unknown-elf-gcc` / `riscv64-linux-gnu-gcc`
- **模拟器与磁盘工具**：`qemu-system-riscv64`、`e2fsprogs`（`mkfs.ext4`）

### 编译内核

```bash
# 自动选择工具链编译内核镜像 kernel-rv
make

# 或手动指定工具链（clang / gnu-elf / gnu-linux）
make TOOLCHAIN=clang
```

### 在 QEMU 上运行

```bash
# 若当前目录无 fs.img / disk.img，Makefile 会自动创建空白 16MB Ext4 镜像并启动 QEMU
make run

# 使用自定义测例磁盘镜像（例如 OS 竞赛官方 sdcard-rv.img）运行：
make run FS=/path/to/sdcard-rv.img
```

---

## 后续迭代计划（Roadmap）

- [ ] 完善动态链接（musl / glibc `ld.so`）与 `libctest`、`busybox`、`lua` 全量测例兼容性
- [ ] 引入写时复制（Copy-on-Write）优化 `fork` 物理页开销
- [ ] 完善多核（SMP）同步原语（自旋锁 / 核间中断 IPI）与多线程 `futex` 支持
- [ ] 扩展网络协议栈（基于 QEMU `virtio-net`）与块缓存性能优化

---

## License

- 本项目原创内核代码采用 [MIT License](LICENSE) 开源。
- `third_party/lwext4/` 目录下的第三方 Ext4 实现遵循其原有许可证，详见 [third_party/lwext4/LICENSE](third_party/lwext4/LICENSE)。
