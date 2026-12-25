#pragma once

#define VIRTIO_MMIO_BASE_VA (0X10001000UL+0xffffffc000000000UL)
#define VIRTIO_SIZE (4096UL*8UL)

#define VIRTIO_MMIO_BASE_PA 0x10001000UL
#define VIRTIO_MMIO_STRIDE 0x1000UL
#define VIRTIO_MMIO_SLOTS 8

#define VIRTIO_MAGIC_VALUE         0x74726976U   // 小端 ASCII "virt"
#define VIRTIO_VERSION_MODERN      2U            // VirtIO 1.0+ (Modern)
#define VIRTIO_DEV_BLK             2U            // 块设备 ID
#define VIRTIO_VENDOR_QEMU         0x554d4551U   // 小端 ASCII "QEMU"

#define VIRTIO_MMIO_MAGIC          0x000  // R: 魔数 0x74726976
#define VIRTIO_MMIO_VERSION        0x004  // R: 版本号 (必须为 2)
#define VIRTIO_MMIO_DEVICE_ID      0x008  // R: 设备类型 (2 = 块设备, 0 = 空槽位)
#define VIRTIO_MMIO_VENDOR_ID      0x00c  // R: 厂商 ID
#define VIRTIO_MMIO_DEV_FEATURES   0x010  // R: 设备支持的特性位 (32位窗口)
#define VIRTIO_MMIO_DEV_FEAT_SEL   0x014  // W: 选择读取低32位(0)还是高32位(1)
#define VIRTIO_MMIO_DRV_FEATURES   0x020  // W: 驱动接受的特性位 (32位窗口)
#define VIRTIO_MMIO_DRV_FEAT_SEL   0x024  // W: 选择写入低32位(0)还是高32位(1)
#define VIRTIO_MMIO_QUEUE_SEL      0x030  // W: 选择要配置的队列号 (块设备用 0)
#define VIRTIO_MMIO_QUEUE_NUM_MAX  0x034  // R: 设备支持的最大队列深度
#define VIRTIO_MMIO_QUEUE_NUM      0x038  // W: 驱动实际使用的队列深度 (2的幂)
#define VIRTIO_MMIO_QUEUE_READY    0x044  // RW: 写 1 启用当前队列
#define VIRTIO_MMIO_QUEUE_NOTIFY   0x050  // W: 敲门铃寄存器 (写入队列号 0)
#define VIRTIO_MMIO_INT_STATUS     0x060  // R: 中断状态
#define VIRTIO_MMIO_INT_ACK        0x064  // W: 中断应答
#define VIRTIO_MMIO_STATUS         0x070  // RW: 设备状态机寄存器 (握手核心!)
#define VIRTIO_MMIO_QUEUE_DESC_LO  0x080  // W: Descriptor Table 物理地址低 32 位
#define VIRTIO_MMIO_QUEUE_DESC_HI  0x084  // W: Descriptor Table 物理地址高 32 位
#define VIRTIO_MMIO_QUEUE_AVAIL_LO 0x090  // W: Available Ring (Driver) 物理地址低 32 位
#define VIRTIO_MMIO_QUEUE_AVAIL_HI 0x094  // W: Available Ring (Driver) 物理地址高 32 位
#define VIRTIO_MMIO_QUEUE_USED_LO  0x0a0  // W: Used Ring (Device) 物理地址低 32 位
#define VIRTIO_MMIO_QUEUE_USED_HI  0x0a4  // W: Used Ring (Device) 物理地址高 32 位
#define VIRTIO_MMIO_CONFIG         0x100  // R: 块设备配置区 (前 8 字节为总扇区数)

#define VIRTIO_STATUS_ACKNOWLEDGE  (1U << 0)  // 1: OS 发现了设备
#define VIRTIO_STATUS_DRIVER       (1U << 1)  // 2: OS 知道如何驱动它
#define VIRTIO_STATUS_DRIVER_OK    (1U << 2)  // 4: 驱动初始化完毕，正式营业
#define VIRTIO_STATUS_FEATURES_OK  (1U << 3)  // 8: 特性协商完成
#define VIRTIO_STATUS_FAILED       (1U << 7)  // 128: 初始化失败

#define VIRTIO_BLK_F_RO            (1U << 5)  // 磁盘只读
#define VIRTIO_BLK_F_SCSI          (1U << 7)  // 支持 SCSI 命令
#define VIRTIO_BLK_F_CONFIG_WCE    (1U << 11) // 写缓存开关
#define VIRTIO_BLK_F_MQ            (1U << 12) // 多队列
#define VIRTIO_F_ANY_LAYOUT        (1U << 27)
#define VIRTIO_RING_F_INDIRECT_DESC (1U << 28) // 间接描述符表
#define VIRTIO_RING_F_EVENT_IDX    (1U << 29)  // 延迟中断优化

#define VIRTIO_VERSION_LEGACY       1U     // Legacy v1 版本号
#define VIRTIO_MMIO_GUEST_PAGE_SIZE 0x028  // W: 页大小，必须写 4096
#define VIRTIO_MMIO_QUEUE_ALIGN     0x03c  // W: Used Ring 对齐边界，写 4096
#define VIRTIO_MMIO_QUEUE_PFN       0x040  // RW: 队列起始物理页号 (pa >> 12)

// 高 32 位 (SEL = 1) 中唯一必须留意的现代规范位：
// Bit 32 在高 32 位窗口里对应 bit 0
#define VIRTIO_F_VERSION_1_HI      (1U << 0)

#define VIRTQ_NUM 8    

#define VIRTQ_DESC_F_NEXT          1          // 后面还有下一个描述符
#define VIRTQ_DESC_F_WRITE         2          // 设备写这段内存 (读盘时数据区/状态区用)

#define VIRTIO_BLK_T_IN 0 
#define VIRTIO_BLK_T_OUT 1     

typedef struct descnode{
    uint64_t addr;
    uint32_t len;
    uint16_t flag;
    uint16_t next;
}__attribute__((packed))descnode;

typedef struct avail{
    uint16_t flag;
    uint16_t idx;
    uint16_t ring[VIRTQ_NUM];
    uint16_t used_event;
}__attribute__((packed))avail;

struct virtq_used_elem{
    uint32_t id;
    uint32_t len;
}__attribute__((packed));

typedef struct virtq_used{
    uint16_t flag;
    uint16_t idx;
    struct virtq_used_elem ring[VIRTQ_NUM];
    uint16_t avail_event;
}__attribute__((packed))virtq_used;

typedef struct virtio_blk_req{//请求头，16字节
    uint32_t type;
    uint32_t reserved;
    uint64_t sector;//扇区号
}__attribute__((packed))virtio_blk_req;

void virtio_init(void);
uint64_t virtio_blk_get_sectors(void);
int virtio_blk_read_sector(uint64_t sector,void *buf);
int virtio_blk_write_sector(uint64_t sector,const void *buf);




