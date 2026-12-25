typedef struct builtin_app {
    const char *name;
    const char *start;
    const char *end;
} builtin_app;

extern char _initproc_start[], _initproc_end[];
extern char user_a_start[], user_a_end[];
extern char user_b_start[],  user_b_end[];
extern char _hello_exec_start[],_hello_exec_end[];

#define MAX_USER_TEST_FILE 10

static const builtin_app apps[] = {
    { "initproc",  _initproc_start,  _initproc_end  },
    { "test_fork", user_a_start, user_a_end },
    { "test_brk",  user_b_start,  user_b_end  },
    {"hello_exec", _hello_exec_start, _hello_exec_end},
};