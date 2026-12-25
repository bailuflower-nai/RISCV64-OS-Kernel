#pragma once

// 标准 Linux asm-generic 错误码
#define EPERM           1   // Operation not permitted (权限不足)
#define ENOENT          2   // No such file or directory (文件或目录不存在)
#define ESRCH           3   // No such process (进程不存在)
#define EINTR           4   // Interrupted system call (系统调用被信号中断)
#define EIO             5   // I/O error (底层磁盘/设备读写错误)
#define ENXIO           6   // No such device or address
#define E2BIG           7   // Argument list too long (execve 参数过长)
#define ENOEXEC         8   // Exec format error (非法 ELF 格式)
#define EBADF           9   // Bad file descriptor (无效或未打开的 fd)
#define ECHILD          10  // No child processes (wait4 时没有子进程)
#define EAGAIN          11  // Try again / 资源暂时不可用 (非阻塞读写)
#define EWOULDBLOCK     EAGAIN
#define ENOMEM          12  // Out of memory (PMM 或内核堆内存不足)
#define EACCES          13  // Permission denied (访问权限拒绝)
#define EFAULT          14  // Bad address (用户态传入非法指针/copy_from_user 失败)
#define EBUSY           16  // Device or resource busy
#define EEXIST          17  // File exists (mkdirat/openat O_EXCL 时目标已存在)
#define EXDEV           18  // Cross-device link
#define ENODEV          19  // No such device
#define ENOTDIR         20  // Not a directory (把普通文件当目录路径解析)
#define EISDIR          21  // Is a directory (对目录执行非法写操作)
#define EINVAL          22  // Invalid argument (无效参数/标志位)
#define ENFILE          23  // File table overflow (系统全局打开文件数达上限)
#define EMFILE          24  // Too many open files (单进程 fd 表满)
#define ENOTTY          25  // Not a typewriter (不支持的 ioctl)
#define EFBIG           27  // File too large
#define ENOSPC          28  // No space left on device (磁盘空间不足)
#define ESPIPE          29  // Illegal seek (对管道/串口执行 lseek)
#define EROFS           30  // Read-only file system
#define EPIPE           32  // Broken pipe (管道读端已关闭时写入)
#define ERANGE          34  // Math result not representable (getcwd 缓冲区太小)

#define ENAMETOOLONG    36  // File name too long (路径名超长)
#define ENOSYS          38  // Function not implemented (未实现的系统调用)
#define ENOTEMPTY       39  // Directory not empty (删除非空目录)
#define ELOOP           40  // Too many symbolic links encountered
#define EOVERFLOW       75  // Value too large for defined data type
