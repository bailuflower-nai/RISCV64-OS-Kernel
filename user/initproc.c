#include "user_sys.h"

static const char *basic_tests[] = {
    "write",
    "getpid",
    "getppid",
    "brk",
    "fork",
    "clone",
    "exit",
    "wait",
    "waitpid",
    "yield",
    "execve",
    "getcwd",
    "chdir",
    "mkdir_",
    "open",
    "openat",
    "close",
    "read",
    "fstat",
    "getdents",
    "unlink",
    "dup",
    "dup2",
    "pipe",
    "gettimeofday",
    "times",
    "uname",
    "sleep",
    "mmap",
    "munmap",
    "mount",
    "umount",
};

static void puts(const char *s) {
    size_t len = 0;
    while (s[len]) len++;
    sys_write(1, s, len);
}

static void putint(long val) {
    char buf[32];
    int i = 0;
    if (val < 0) {
        puts("-");
        val = -val;
    }
    if (val == 0) {
        puts("0");
        return;
    }
    while (val > 0) {
        buf[i++] = '0' + (val % 10);
        val /= 10;
    }
    while (i > 0) {
        sys_write(1, &buf[--i], 1);
    }
}

static void run_cmd(const char *path, char *const argv[], char *const envp[]) {
    int pid = fork();
    if (pid == 0) {
        sys_execve(path, argv, envp);
        puts("[initproc] execve failed: ");
        puts(path);
        puts("\n");
        sys_exit(127);
    }
    if (pid < 0) {
        puts("[initproc] fork failed for: ");
        puts(path);
        puts("\n");
        return;
    }
    int status = 0;
    sys_wait4(pid, &status, 0, NULL);
}

static void run_one_test(const char *name) {
    char *argv[] = { (char *)name, NULL };
    char *envp[] = { NULL };
    run_cmd(name, argv, envp);
}

static void run_busybox_script(const char *dir, const char *script) {
    if (sys_chdir(dir) != 0) {
        puts("[initproc] chdir failed: ");
        puts(dir);
        puts("\n");
        return;
    }
    char *argv[] = { "./busybox", "sh", (char *)script, NULL };
    char *envp[] = { "PATH=/:/musl:/glibc:/bin", "HOME=/", NULL };
    run_cmd("./busybox", argv, envp);
}

int main(void) {
    puts("initproc started, pid = ");
    putint(sys_getpid());
    puts("\n");

    if (sys_chdir("/musl/basic") == 0) {
        puts("#### OS COMP TEST GROUP START basic-musl ####\n");
        for (size_t i = 0; i < sizeof(basic_tests) / sizeof(basic_tests[0]); i++) {
            run_one_test(basic_tests[i]);
        }
        puts("#### OS COMP TEST GROUP END basic-musl ####\n");
    } else {
        puts("[initproc] chdir /musl/basic failed!\n");
    }

    if (sys_chdir("/glibc/basic") == 0) {
        puts("#### OS COMP TEST GROUP START basic-glibc ####\n");
        for (size_t i = 0; i < sizeof(basic_tests) / sizeof(basic_tests[0]); i++) {
            run_one_test(basic_tests[i]);
        }
        puts("#### OS COMP TEST GROUP END basic-glibc ####\n");
    } else {
        puts("[initproc] chdir /glibc/basic failed!\n");
    }

    run_busybox_script("/musl", "busybox_testcode.sh");
    run_busybox_script("/musl", "lua_testcode.sh");
    run_busybox_script("/musl", "libctest_testcode.sh");
    run_busybox_script("/glibc", "busybox_testcode.sh");
    run_busybox_script("/glibc", "lua_testcode.sh");

    while (1) {
        int status = 0;
        int pid = wait(&status);
        if (pid <= 0) {
            puts("[initproc] all tests finished, system idle.\n");
            break;
        }
    }
    return 0;
}
