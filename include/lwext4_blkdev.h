#pragma once

struct ext4_blockdev;

struct ext4_blockdev *lwext4_get_virtio_bdev(void);
int lwext4_mount_root(void);
int lwext4_umount_root(void);
