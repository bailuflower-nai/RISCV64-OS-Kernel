#include "kernel.h"
#include <ext4.h>
#include <ext4_blockdev.h>

/* ======================== 1. Allocator Hooks ======================== */

void *ext4_user_malloc(size_t size) {
    return kernel_malloc(size);
}

void *ext4_user_calloc(size_t num, size_t size) {
    if (num != 0 && size > ((size_t)-1) / num) {
        return NULL;
    }
    return kernel_kzalloc(num * size);
}

void *ext4_user_realloc(void *ptr, size_t size) {
    return kernel_realloc(ptr, size);
}

void ext4_user_free(void *ptr) {
    kernel_free(ptr);
}

/* ======================== 2. Freestanding qsort ===================== */

static void swap_bytes(uint8_t *a, uint8_t *b, size_t size) {
    while (size--) {
        uint8_t t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

static void sift_down(uint8_t *base, size_t start, size_t end, size_t size,
                      int (*compar)(const void *, const void *)) {
    size_t root = start;
    while (root * 2 + 1 <= end) {
        size_t child = root * 2 + 1;
        size_t swap_idx = root;
        if (compar(base + swap_idx * size, base + child * size) < 0) {
            swap_idx = child;
        }
        if (child + 1 <= end &&
            compar(base + swap_idx * size, base + (child + 1) * size) < 0) {
            swap_idx = child + 1;
        }
        if (swap_idx == root) {
            return;
        }
        swap_bytes(base + root * size, base + swap_idx * size, size);
        root = swap_idx;
    }
}

void qsort(void *base, size_t nmemb, size_t size,
           int (*compar)(const void *, const void *)) {
    if (nmemb < 2 || size == 0) {
        return;
    }
    uint8_t *arr = (uint8_t *)base;
    for (size_t start = (nmemb - 2) / 2 + 1; start > 0; start--) {
        sift_down(arr, start - 1, nmemb - 1, size, compar);
    }
    for (size_t end = nmemb - 1; end > 0; end--) {
        swap_bytes(arr, arr + end * size, size);
        sift_down(arr, 0, end - 1, size, compar);
    }
}

/* ======================== 3. VirtIO Block Device ==================== */

#define VIRTIO_BLK_SECTOR_SIZE 512U
#define LWEXT4_ROOT_DEV_NAME   "virtio0"

static int virtio_bdev_open(struct ext4_blockdev *bdev) {
    uint64_t sectors = virtio_blk_get_sectors();
    if (sectors == 0) {
        return EIO;
    }
    bdev->bdif->ph_bsize = VIRTIO_BLK_SECTOR_SIZE;
    bdev->bdif->ph_bcnt = sectors;
    bdev->part_offset = 0;
    bdev->part_size = sectors * VIRTIO_BLK_SECTOR_SIZE;
    return EOK;
}

static int virtio_bdev_bread(struct ext4_blockdev *bdev, void *buf,
                             uint64_t blk_id, uint32_t blk_cnt) {
    (void)bdev;
    uint8_t *dst = (uint8_t *)buf;
    for (uint32_t i = 0; i < blk_cnt; i++) {
        if (virtio_blk_read_sector(blk_id + i, dst + (uint64_t)i * VIRTIO_BLK_SECTOR_SIZE) != 0) {
            return EIO;
        }
    }
    return EOK;
}

static int virtio_bdev_bwrite(struct ext4_blockdev *bdev, const void *buf,
                              uint64_t blk_id, uint32_t blk_cnt) {
    (void)bdev;
    const uint8_t *src = (const uint8_t *)buf;
    for (uint32_t i = 0; i < blk_cnt; i++) {
        if (virtio_blk_write_sector(blk_id + i, src + (uint64_t)i * VIRTIO_BLK_SECTOR_SIZE) != 0) {
            return EIO;
        }
    }
    return EOK;
}

static int virtio_bdev_close(struct ext4_blockdev *bdev) {
    (void)bdev;
    return EOK;
}

EXT4_BLOCKDEV_STATIC_INSTANCE(virtio_bdev, VIRTIO_BLK_SECTOR_SIZE, 0,
                              virtio_bdev_open, virtio_bdev_bread,
                              virtio_bdev_bwrite, virtio_bdev_close,
                              NULL, NULL);

struct ext4_blockdev *lwext4_get_virtio_bdev(void) {
    return &virtio_bdev;
}

int lwext4_mount_root(void) {
    int rc = ext4_device_register(&virtio_bdev, LWEXT4_ROOT_DEV_NAME);
    if (rc != EOK) {
        return -rc;
    }
    rc = ext4_mount(LWEXT4_ROOT_DEV_NAME, "/", false);
    if (rc != EOK) {
        ext4_device_unregister(LWEXT4_ROOT_DEV_NAME);
        return -rc;
    }
    return 0;
}

int lwext4_umount_root(void) {
    int rc = ext4_umount("/");
    if (rc != EOK) {
        return -rc;
    }
    rc = ext4_device_unregister(LWEXT4_ROOT_DEV_NAME);
    if (rc != EOK) {
        return -rc;
    }
    return 0;
}
