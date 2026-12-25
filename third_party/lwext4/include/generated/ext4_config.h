#ifndef GENERATED_EXT4_CONFIG_H_
#define GENERATED_EXT4_CONFIG_H_

#include <stddef.h>

/* Freestanding RV64 kernel configuration for lwext4 */
#define CONFIG_EXT_FEATURE_SET_LVL      4 /* F_SET_EXT4 */
#define CONFIG_JOURNALING_ENABLE        1
#define CONFIG_XATTR_ENABLE             1
#define CONFIG_EXTENTS_ENABLE           1

#define CONFIG_HAVE_OWN_ERRNO           1
#define CONFIG_HAVE_OWN_OFLAGS          1
#define CONFIG_HAVE_OWN_ASSERT          1

#define CONFIG_DEBUG_PRINTF             0
#define CONFIG_DEBUG_ASSERT             1

#define CONFIG_BLOCK_DEV_ENABLE_STATS   0
#define CONFIG_BLOCK_DEV_CACHE_SIZE     32

#define CONFIG_EXT4_MAX_BLOCKDEV_NAME   32
#define CONFIG_EXT4_BLOCKDEVS_COUNT     2
#define CONFIG_EXT4_MAX_MP_NAME         32
#define CONFIG_EXT4_MOUNTPOINTS_COUNT   2

#define CONFIG_UNALIGNED_ACCESS         0
#define CONFIG_USE_USER_MALLOC          1

void *ext4_user_malloc(size_t size);
void *ext4_user_calloc(size_t num, size_t size);
void *ext4_user_realloc(void *ptr, size_t size);
void  ext4_user_free(void *ptr);

#endif /* GENERATED_EXT4_CONFIG_H_ */
