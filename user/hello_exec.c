#include "user_sys.h"

static void puts(const char *s) {
    size_t len = 0;
    while (s[len]) len++;
    sys_write(1, s, len);
}

int main(int argc, char *argv[]) {
    puts("[hello_exec] I'm alive! argc = ");
    char c = '0' + (char)argc;
    sys_write(1, &c, 1);
    puts("\n");

    for (int i = 0; i < argc; i++) {
        puts("  argv: ");
        puts(argv[i]);
        puts("\n");
    }
    return 77; // 返回一个好认的退出码，交给父进程 wait4 验收
}