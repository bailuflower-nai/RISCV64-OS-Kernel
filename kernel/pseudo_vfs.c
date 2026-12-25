#include "kernel.h"

extern process all_process[MAX_PROC];
extern mounttable mount_table[MAX_MOUNT];
//伪文件系统

typedef struct pseudo_mem_file {
    char  *data;
    size_t size;
    uint64_t ino;
} pseudo_mem_file;

static int64_t pseudo_mem_read(vfs_file *vfile, void *buf, size_t len) {
    pseudo_mem_file *mf = (pseudo_mem_file *)vfile->priv;
    if (!mf || !mf->data || len == 0) {
        return 0;
    }
    if (vfile->offset >= mf->size) {
        return 0;
    }
    size_t avail = mf->size - (size_t)vfile->offset;
    size_t n = (len < avail) ? len : avail;
    memcpy(buf, mf->data + vfile->offset, n);
    vfile->offset += n;
    return (int64_t)n;
}

static int64_t pseudo_mem_write(vfs_file *vfile, const void *buf, size_t len) {
    (void)vfile; (void)buf; (void)len;
    return -EROFS;
}

static int pseudo_mem_close(vfs_file *vfile) {
    pseudo_mem_file *mf = (pseudo_mem_file *)vfile->priv;
    if (mf) {
        if (mf->data) {
            kernel_free(mf->data);
        }
        kernel_free(mf);
        vfile->priv = NULL;
    }
    return 0;
}

static int pseudo_mem_stat(vfs_file *vfile, struct kstat *st) {
    pseudo_mem_file *mf = (pseudo_mem_file *)vfile->priv;
    memset(st, 0, sizeof(struct kstat));
    st->st_dev = 2;
    st->st_ino = mf ? mf->ino : 100;
    st->st_mode = S_IFREG | 0444;
    st->st_nlink = 1;
    st->st_size = mf ? (int64_t)mf->size : 0;
    st->st_blksize = 4096;
    return 0;
}

static const struct vfs_file_ops pseudo_mem_ops = {
    .read     = pseudo_mem_read,
    .write    = pseudo_mem_write,
    .close    = pseudo_mem_close,
    .stat     = pseudo_mem_stat,
    .getdents = NULL,
};

static vfs_file *pseudo_mem_create(const char *path, uint32_t flags,
                                   const char *content, size_t len, uint64_t ino) {
    pseudo_mem_file *mf = (pseudo_mem_file *)kernel_kzalloc(sizeof(pseudo_mem_file));
    if (!mf) {
        return NULL;
    }
    if (len > 0) {
        mf->data = (char *)kernel_malloc(len);
        if (!mf->data) {
            kernel_free(mf);
            return NULL;
        }
        memcpy(mf->data, content, len);
    }
    mf->size = len;
    mf->ino = ino;

    vfs_file *vf = vfs_file_alloc(VFS_TYPE_FILE, flags, &pseudo_mem_ops, mf);
    if (!vf) {
        if (mf->data) kernel_free(mf->data);
        kernel_free(mf);
        return NULL;
    }
    strncpy(vf->path, path, MAX_PATH - 1);
    vf->path[MAX_PATH - 1] = '\0';
    return vf;
}

static int64_t dev_null_read(vfs_file *vfile, void *buf, size_t len) {
    (void)vfile; (void)buf; (void)len;
    return 0;
}

static int64_t dev_null_write(vfs_file *vfile, const void *buf, size_t len) {
    (void)vfile; (void)buf;
    return (int64_t)len;
}

static int dev_chr_close(vfs_file *vfile) {
    (void)vfile;
    return 0;
}

static int dev_chr_stat(vfs_file *vfile, struct kstat *st) {
    memset(st, 0, sizeof(struct kstat));
    st->st_dev = 2;
    st->st_ino = (uint64_t)(uintptr_t)vfile->ops;
    st->st_mode = S_IFCHR | 0666;
    st->st_nlink = 1;
    st->st_blksize = 4096;
    return 0;
}

static const struct vfs_file_ops dev_null_ops = {
    .read     = dev_null_read,
    .write    = dev_null_write,
    .close    = dev_chr_close,
    .stat     = dev_chr_stat,
    .getdents = NULL,
};

static int64_t dev_zero_read(vfs_file *vfile, void *buf, size_t len) {
    (void)vfile;
    memset(buf, 0, len);
    return (int64_t)len;
}

static const struct vfs_file_ops dev_zero_ops = {
    .read     = dev_zero_read,
    .write    = dev_null_write,
    .close    = dev_chr_close,
    .stat     = dev_chr_stat,
    .getdents = NULL,
};

static uint64_t pseudo_rng_state = 0xd1b54a32d192ed03UL;

static int64_t dev_urandom_read(vfs_file *vfile, void *buf, size_t len) {
    (void)vfile;
    uint64_t t = 0;
    __asm__ volatile("csrr %0, time" : "=r"(t));
    pseudo_rng_state ^= t + 0x9e3779b97f4a7c15UL;
    uint8_t *dst = (uint8_t *)buf;
    for (size_t i = 0; i < len; i++) {
        uint64_t x = pseudo_rng_state;
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        pseudo_rng_state = x;
        dst[i] = (uint8_t)((x * 0x2545f4914f6cdd1dUL) >> 56);
    }
    return (int64_t)len;
}

static const struct vfs_file_ops dev_urandom_ops = {
    .read     = dev_urandom_read,
    .write    = dev_null_write,
    .close    = dev_chr_close,
    .stat     = dev_chr_stat,
    .getdents = NULL,
};

static const struct vfs_file_ops dev_rtc_ops = {
    .read     = dev_null_read,
    .write    = dev_null_write,
    .close    = dev_chr_close,
    .stat     = dev_chr_stat,
    .getdents = NULL,
};

static int parse_pid_str(const char *s, int *out_pid) {
    if (!s || s[0] < '0' || s[0] > '9') {
        return 0;
    }
    int val = 0;
    for (size_t i = 0; s[i]; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return 0;
        }
        val = val * 10 + (s[i] - '0');
    }
    if (val <= 0) {
        return 0;
    }
    *out_pid = val;
    return 1;
}

static process *find_proc_by_pid(int pid) {
    for (int i = 0; i < MAX_PROC; i++) {
        if (all_process[i].state != unused && all_process[i].pid == pid) {
            return &all_process[i];
        }
    }
    return NULL;
}

static int match_proc_pid_path(const char *path, process **out_proc, const char **out_sub) {
    if (strncmp(path, "/proc/", 6) != 0) {
        return 0;
    }
    const char *p = path + 6;
    const char *slash = p;
    while (*slash && *slash != '/') {
        slash++;
    }
    size_t seg_len = (size_t)(slash - p);
    if (seg_len == 0 || seg_len >= 16) {
        return 0;
    }
    char seg[16];
    memcpy(seg, p, seg_len);
    seg[seg_len] = '\0';

    process *target = NULL;
    if (strcmp(seg, "self") == 0) {
        extern process *cur_running_process;
        target = cur_running_process;
    } else {
        int pid = 0;
        if (!parse_pid_str(seg, &pid)) {
            return 0;
        }
        target = find_proc_by_pid(pid);
    }
    if (!target) {
        return -ENOENT;
    }
    *out_proc = target;
    *out_sub = (*slash == '/') ? (slash + 1) : "";
    return 1;
}

static int64_t pseudo_dir_read(vfs_file *vfile, void *buf, size_t len) {
    (void)vfile; (void)buf; (void)len;
    return -EISDIR;
}

static int64_t pseudo_dir_write(vfs_file *vfile, const void *buf, size_t len) {
    (void)vfile; (void)buf; (void)len;
    return -EISDIR;
}

static int pseudo_dir_close(vfs_file *vfile) {
    (void)vfile;
    return 0;
}

static int pseudo_dir_stat(vfs_file *vfile, struct kstat *st) {
    (void)vfile;
    memset(st, 0, sizeof(struct kstat));
    st->st_dev = 2;
    st->st_ino = 50;
    st->st_mode = S_IFDIR | 0555;
    st->st_nlink = 2;
    st->st_size = 4096;
    st->st_blksize = 4096;
    return 0;
}

typedef struct pseudo_dirent_item {
    uint64_t ino;
    uint8_t  type;
    char     name[32];
} pseudo_dirent_item;

static int64_t emit_pseudo_dirents(vfs_file *vfile, void *buf, size_t len,
                                   const pseudo_dirent_item *items, size_t count) {
    uint8_t *out = (uint8_t *)buf;
    size_t pos = 0;
    size_t idx = (size_t)vfile->offset;

    while (idx < count) {
        size_t name_len = strlen(items[idx].name);
        size_t reclen = align_up(offsetof(struct linux_dirent64, d_name) + name_len + 1, 8UL);
        if (pos + reclen > len) {
            if (pos == 0) {
                return -EINVAL;
            }
            break;
        }
        struct linux_dirent64 *ent = (struct linux_dirent64 *)(out + pos);
        memset(ent, 0, reclen);
        ent->d_ino = items[idx].ino;
        ent->d_off = (int64_t)(idx + 1);
        ent->d_reclen = (uint16_t)reclen;
        ent->d_type = items[idx].type;
        memcpy(ent->d_name, items[idx].name, name_len);
        ent->d_name[name_len] = '\0';
        pos += reclen;
        idx++;
    }
    vfile->offset = idx;
    return (int64_t)pos;
}

static int64_t proc_root_getdents(vfs_file *vfile, void *buf, size_t len) {
    pseudo_dirent_item items[MAX_PROC + 8];
    size_t n = 0;

    items[n++] = (pseudo_dirent_item){ .ino = 50, .type = DT_DIR, .name = "." };
    items[n++] = (pseudo_dirent_item){ .ino = 2,  .type = DT_DIR, .name = ".." };
    items[n++] = (pseudo_dirent_item){ .ino = 51, .type = DT_REG, .name = "mounts" };
    items[n++] = (pseudo_dirent_item){ .ino = 52, .type = DT_REG, .name = "meminfo" };
    items[n++] = (pseudo_dirent_item){ .ino = 53, .type = DT_REG, .name = "uptime" };
    items[n++] = (pseudo_dirent_item){ .ino = 54, .type = DT_DIR, .name = "self" };

    for (int i = 0; i < MAX_PROC && n < MAX_PROC + 8; i++) {
        if (all_process[i].state != unused && all_process[i].pid > 0) {
            items[n].ino = 1000 + (uint64_t)all_process[i].pid;
            items[n].type = DT_DIR;
            snprintf(items[n].name, sizeof(items[n].name), "%d", all_process[i].pid);
            n++;
        }
    }
    return emit_pseudo_dirents(vfile, buf, len, items, n);
}

static int64_t simple_dir_getdents(vfs_file *vfile, void *buf, size_t len) {
    static const pseudo_dirent_item items[2] = {
        { .ino = 60, .type = DT_DIR, .name = "." },
        { .ino = 2,  .type = DT_DIR, .name = ".." },
    };
    return emit_pseudo_dirents(vfile, buf, len, items, 2);
}

static const struct vfs_file_ops proc_root_dir_ops = {
    .read     = pseudo_dir_read,
    .write    = pseudo_dir_write,
    .close    = pseudo_dir_close,
    .stat     = pseudo_dir_stat,
    .getdents = proc_root_getdents,
};

static const struct vfs_file_ops pseudo_simple_dir_ops = {
    .read     = pseudo_dir_read,
    .write    = pseudo_dir_write,
    .close    = pseudo_dir_close,
    .stat     = pseudo_dir_stat,
    .getdents = simple_dir_getdents,
};

static size_t build_proc_mounts(char *buf, size_t cap) {
    int n = snprintf(buf, cap, "/dev/root / ext4 rw,relatime 0 0\n");
    if (n < 0) return 0;
    size_t pos = (size_t)n;
    for (int i = 0; i < MAX_MOUNT && pos + 64 < cap; i++) {
        if (!mount_table[i].used) continue;
        const char *src = mount_table[i].source[0] ? mount_table[i].source : "none";
        const char *fs  = mount_table[i].fstype[0] ? mount_table[i].fstype : "ext4";
        int m = snprintf(buf + pos, cap - pos, "%s %s %s rw 0 0\n",
                         src, mount_table[i].target, fs);
        if (m > 0) pos += (size_t)m;
    }
    return pos;
}

static size_t build_proc_meminfo(char *buf, size_t cap) {
    int n = snprintf(buf, cap,
                     "MemTotal:       131072 kB\n"
                     "MemFree:         65536 kB\n"
                     "MemAvailable:    65536 kB\n"
                     "Buffers:             0 kB\n"
                     "Cached:              0 kB\n"
                     "SwapCached:          0 kB\n"
                     "SwapTotal:           0 kB\n"
                     "SwapFree:            0 kB\n");
    return (n > 0) ? (size_t)n : 0;
}

static size_t build_proc_uptime(char *buf, size_t cap) {
    uint64_t t = 0;
    __asm__ volatile("csrr %0, time" : "=r"(t));
    uint64_t sec = t / 10000000UL;
    uint64_t cs = (t % 10000000UL) / 100000UL;
    int n = snprintf(buf, cap, "%lu.%02lu %lu.%02lu\n",
                     (unsigned long)sec, (unsigned long)cs,
                     (unsigned long)sec, (unsigned long)cs);
    return (n > 0) ? (size_t)n : 0;
}

static size_t build_proc_pid_stat(process *p, char *buf, size_t cap) {
    char st_ch = 'R';
    if (p->state == sleeping) st_ch = 'S';
    else if (p->state == zombie) st_ch = 'Z';
    int ppid = (p->father) ? p->father->pid : 0;
    int n = snprintf(buf, cap,
                     "%d (oskernel) %c %d %d %d 0 -1 0 0 0 0 0 0 0 0 0 20 0 1 0 0 4096 1\n",
                     p->pid, st_ch, ppid, p->pid, p->pid);
    return (n > 0) ? (size_t)n : 0;
}

static size_t build_proc_pid_status(process *p, char *buf, size_t cap) {
    int ppid = (p->father) ? p->father->pid : 0;
    int n = snprintf(buf, cap,
                     "Name:\toskernel\n"
                     "State:\tR (running)\n"
                     "Pid:\t%d\n"
                     "PPid:\t%d\n"
                     "Uid:\t0\t0\t0\t0\n"
                     "Gid:\t0\t0\t0\t0\n"
                     "VmSize:\t    4096 kB\n"
                     "VmRSS:\t    1024 kB\n",
                     p->pid, ppid);
    return (n > 0) ? (size_t)n : 0;
}

int pseudo_vfs_is_bin_applet(const char *path) {
    return (strcmp(path, "/bin/ls") == 0 ||
            strcmp(path, "/bin/sh") == 0 ||
            strcmp(path, "/bin/sleep") == 0 ||
            strcmp(path, "/bin/busybox") == 0);
}

int pseudo_vfs_is_dir(const char *abs_path) {
    if (!abs_path) return 0;
    if (strcmp(abs_path, "/proc") == 0 ||
        strcmp(abs_path, "/dev") == 0 ||
        strcmp(abs_path, "/dev/misc") == 0 ||
        strcmp(abs_path, "/bin") == 0) {
        return 1;
    }
    process *p = NULL;
    const char *sub = NULL;
    if (match_proc_pid_path(abs_path, &p, &sub) == 1 && sub[0] == '\0') {
        return 1;
    }
    return 0;
}

int pseudo_vfs_stat(const char *abs_path, struct kstat *st) {
    if (!abs_path || !st) return 0;

    if (pseudo_vfs_is_dir(abs_path)) {
        memset(st, 0, sizeof(struct kstat));
        st->st_dev = 2;
        st->st_ino = 50;
        st->st_mode = S_IFDIR | 0555;
        st->st_nlink = 2;
        st->st_size = 4096;
        st->st_blksize = 4096;
        return 1;
    }

    if (strcmp(abs_path, "/dev/null") == 0 ||
        strcmp(abs_path, "/dev/zero") == 0 ||
        strcmp(abs_path, "/dev/urandom") == 0 ||
        strcmp(abs_path, "/dev/random") == 0 ||
        strcmp(abs_path, "/dev/tty") == 0 ||
        strcmp(abs_path, "/dev/console") == 0 ||
        strcmp(abs_path, "/dev/misc/rtc") == 0 ||
        strcmp(abs_path, "/dev/rtc") == 0 ||
        strcmp(abs_path, "/dev/rtc0") == 0) {
        memset(st, 0, sizeof(struct kstat));
        st->st_dev = 2;
        st->st_ino = 70;
        st->st_mode = S_IFCHR | 0666;
        st->st_nlink = 1;
        st->st_blksize = 4096;
        return 1;
    }

    if (strcmp(abs_path, "/proc/mounts") == 0 ||
        strcmp(abs_path, "/etc/mtab") == 0 ||
        strcmp(abs_path, "/proc/meminfo") == 0 ||
        strcmp(abs_path, "/proc/uptime") == 0) {
        memset(st, 0, sizeof(struct kstat));
        st->st_dev = 2;
        st->st_ino = 80;
        st->st_mode = S_IFREG | 0444;
        st->st_nlink = 1;
        st->st_size = 256;
        st->st_blksize = 4096;
        return 1;
    }

    if (pseudo_vfs_is_bin_applet(abs_path)) {
        memset(st, 0, sizeof(struct kstat));
        st->st_dev = 2;
        st->st_ino = 90;
        st->st_mode = S_IFREG | 0755;
        st->st_nlink = 1;
        st->st_size = 1024;
        st->st_blksize = 4096;
        return 1;
    }

    process *p = NULL;
    const char *sub = NULL;
    int m = match_proc_pid_path(abs_path, &p, &sub);
    if (m == 1) {
        if (strcmp(sub, "stat") == 0 || strcmp(sub, "cmdline") == 0 || strcmp(sub, "status") == 0) {
            memset(st, 0, sizeof(struct kstat));
            st->st_dev = 2;
            st->st_ino = 2000 + (uint64_t)p->pid;
            st->st_mode = S_IFREG | 0444;
            st->st_nlink = 1;
            st->st_size = 128;
            st->st_blksize = 4096;
            return 1;
        }
    }
    return 0;
}

int pseudo_vfs_open(const char *abs_path, uint32_t flags, vfs_file **out_file) {
    if (!abs_path || !out_file) return 0;

    if (strcmp(abs_path, "/dev/null") == 0) {
        vfs_file *vf = vfs_file_alloc(VFS_TYPE_FILE, flags, &dev_null_ops, NULL);
        if (!vf) return -ENOMEM;
        strcpy(vf->path, "/dev/null");
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/dev/zero") == 0) {
        vfs_file *vf = vfs_file_alloc(VFS_TYPE_FILE, flags, &dev_zero_ops, NULL);
        if (!vf) return -ENOMEM;
        strcpy(vf->path, "/dev/zero");
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/dev/urandom") == 0 || strcmp(abs_path, "/dev/random") == 0) {
        vfs_file *vf = vfs_file_alloc(VFS_TYPE_FILE, flags, &dev_urandom_ops, NULL);
        if (!vf) return -ENOMEM;
        strncpy(vf->path, abs_path, MAX_PATH - 1);
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/dev/tty") == 0 || strcmp(abs_path, "/dev/console") == 0) {
        vfs_file *vf = vfs_console_create(flags);
        if (!vf) return -ENOMEM;
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/dev/misc/rtc") == 0 ||
        strcmp(abs_path, "/dev/rtc") == 0 ||
        strcmp(abs_path, "/dev/rtc0") == 0) {
        vfs_file *vf = vfs_file_alloc(VFS_TYPE_FILE, flags, &dev_rtc_ops, NULL);
        if (!vf) return -ENOMEM;
        strncpy(vf->path, abs_path, MAX_PATH - 1);
        *out_file = vf;
        return 1;
    }

    if (strcmp(abs_path, "/proc") == 0) {
        vfs_file *vf = vfs_file_alloc(VFS_TYPE_DIR, flags, &proc_root_dir_ops, NULL);
        if (!vf) return -ENOMEM;
        strcpy(vf->path, "/proc");
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/dev") == 0 ||
        strcmp(abs_path, "/dev/misc") == 0 ||
        strcmp(abs_path, "/bin") == 0) {
        vfs_file *vf = vfs_file_alloc(VFS_TYPE_DIR, flags, &pseudo_simple_dir_ops, NULL);
        if (!vf) return -ENOMEM;
        strncpy(vf->path, abs_path, MAX_PATH - 1);
        *out_file = vf;
        return 1;
    }

    if (strcmp(abs_path, "/proc/mounts") == 0 || strcmp(abs_path, "/etc/mtab") == 0) {
        char buf[512];
        size_t len = build_proc_mounts(buf, sizeof(buf));
        vfs_file *vf = pseudo_mem_create(abs_path, flags, buf, len, 51);
        if (!vf) return -ENOMEM;
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/proc/meminfo") == 0) {
        char buf[512];
        size_t len = build_proc_meminfo(buf, sizeof(buf));
        vfs_file *vf = pseudo_mem_create(abs_path, flags, buf, len, 52);
        if (!vf) return -ENOMEM;
        *out_file = vf;
        return 1;
    }
    if (strcmp(abs_path, "/proc/uptime") == 0) {
        char buf[64];
        size_t len = build_proc_uptime(buf, sizeof(buf));
        vfs_file *vf = pseudo_mem_create(abs_path, flags, buf, len, 53);
        if (!vf) return -ENOMEM;
        *out_file = vf;
        return 1;
    }

    process *p = NULL;
    const char *sub = NULL;
    int m = match_proc_pid_path(abs_path, &p, &sub);
    if (m < 0) {
        return m;
    }
    if (m == 1) {
        if (sub[0] == '\0') {
            vfs_file *vf = vfs_file_alloc(VFS_TYPE_DIR, flags, &pseudo_simple_dir_ops, NULL);
            if (!vf) return -ENOMEM;
            strncpy(vf->path, abs_path, MAX_PATH - 1);
            *out_file = vf;
            return 1;
        }
        if (strcmp(sub, "stat") == 0) {
            char buf[256];
            size_t len = build_proc_pid_stat(p, buf, sizeof(buf));
            vfs_file *vf = pseudo_mem_create(abs_path, flags, buf, len, 2000 + (uint64_t)p->pid);
            if (!vf) return -ENOMEM;
            *out_file = vf;
            return 1;
        }
        if (strcmp(sub, "status") == 0) {
            char buf[256];
            size_t len = build_proc_pid_status(p, buf, sizeof(buf));
            vfs_file *vf = pseudo_mem_create(abs_path, flags, buf, len, 3000 + (uint64_t)p->pid);
            if (!vf) return -ENOMEM;
            *out_file = vf;
            return 1;
        }
        if (strcmp(sub, "cmdline") == 0) {
            const char cmd[] = "oskernel";
            vfs_file *vf = pseudo_mem_create(abs_path, flags, cmd, sizeof(cmd), 4000 + (uint64_t)p->pid);
            if (!vf) return -ENOMEM;
            *out_file = vf;
            return 1;
        }
        return -ENOENT;
    }

    return 0;
}

int pseudo_vfs_ioctl(vfs_file *vfile, uint64_t req, uint64_t arg) {
    if (!vfile || vfile->ops != &dev_rtc_ops) {
        return 1; // 未命中虚拟设备，交给调用方处理
    }
    if ((uint32_t)req == (uint32_t)RTC_RD_TIME) {
        uint64_t t = 0;
        __asm__ volatile("csrr %0, time" : "=r"(t));
        uint64_t sec = t / 10000000UL;
        struct linux_rtc_time rt;
        memset(&rt, 0, sizeof(rt));
        rt.tm_sec  = (int)(sec % 60);
        rt.tm_min  = (int)((sec / 60) % 60);
        rt.tm_hour = (int)((sec / 3600) % 24);
        rt.tm_mday = 1;
        rt.tm_mon  = 0;
        rt.tm_year = 126; // 1900 + 126 = 2026
        extern process *cur_running_process;
        int64_t err = copy_to_user(cur_running_process->pagetable, arg, &rt, sizeof(rt));
        return (err < 0) ? (int)err : 0;
    }
    return -ENOTTY;
}
