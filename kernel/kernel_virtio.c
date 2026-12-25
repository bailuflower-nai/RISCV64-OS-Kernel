#include "kernel.h"

struct virtq_mem{
    struct descnode desc[VIRTQ_NUM];
    struct avail avail;
    uint8_t padding0[4096-sizeof(descnode)*VIRTQ_NUM-sizeof(avail)];
    struct virtq_used used;
    uint8_t padding1[4096-sizeof(virtq_used)];
}__attribute__((aligned(4096)));

_Static_assert(offsetof(struct virtq_mem, used) == 4096, "virtq used offset must be 4096");

static struct virtq_mem virtio_mem;//legacy协议专用

static descnode *virtio_desc=NULL;
static avail *virtio_avail=NULL;
static  volatile virtq_used *virtio_used=NULL;
static uint16_t last_used_idx=0;

static uint64_t disk_sectors=0;

static struct virtio_blk_req blk_req;
static volatile uint8_t blk_status;

uint64_t virtio_blk_base=0;

static inline void virtio_write(uint32_t offset,uint32_t val){
    *((volatile uint32_t *)(virtio_blk_base+offset))=val;
}

static inline uint32_t virtio_read(uint32_t offset){
    return *((volatile uint32_t *)(virtio_blk_base+offset));
}

void virtio_init(void){
    for(int i=0;i<VIRTIO_MMIO_SLOTS;i++){//找设备
        uint64_t pa=VIRTIO_MMIO_BASE_PA+i*VIRTIO_MMIO_STRIDE;
        uint64_t va=pa+KERNEL_OFFSET;
        uint32_t magic=*(volatile uint32_t *)(va+VIRTIO_MMIO_MAGIC);
        uint32_t dev_id=*(volatile uint32_t *)(va+VIRTIO_MMIO_DEVICE_ID);
        if(magic==VIRTIO_MAGIC_VALUE && dev_id==VIRTIO_DEV_BLK){
            virtio_blk_base=va;
            break;
        }
    }
    if(!virtio_blk_base)panic("device not found!\n");

    uint32_t version=virtio_read(VIRTIO_MMIO_VERSION);
    if(version!=VIRTIO_VERSION_MODERN && version!=VIRTIO_VERSION_LEGACY)panic("unsupported version!\n");

    uint32_t status=0;
    virtio_write(VIRTIO_MMIO_STATUS,status);

    status|=VIRTIO_STATUS_ACKNOWLEDGE;
    virtio_write(VIRTIO_MMIO_STATUS,status);
    status|=VIRTIO_STATUS_DRIVER;
    virtio_write(VIRTIO_MMIO_STATUS,status);//认领这个驱动

    memset(&virtio_mem,0,sizeof(struct virtq_mem));
    uint64_t desc_pa=(uint64_t)virtio_mem.desc-KERNEL_OFFSET;
    uint64_t avail_pa=(uint64_t)&virtio_mem.avail-KERNEL_OFFSET;
    uint64_t used_pa=(uint64_t)&virtio_mem.used-KERNEL_OFFSET;

    if(version==VIRTIO_VERSION_LEGACY){
        virtio_write(VIRTIO_MMIO_DEV_FEAT_SEL,0);
        uint32_t feature=virtio_read(VIRTIO_MMIO_DEV_FEATURES);
        feature&=~(VIRTIO_BLK_F_RO | VIRTIO_BLK_F_SCSI | VIRTIO_BLK_F_CONFIG_WCE | VIRTIO_BLK_F_MQ | VIRTIO_F_ANY_LAYOUT | VIRTIO_RING_F_INDIRECT_DESC | VIRTIO_RING_F_EVENT_IDX);
        virtio_write(VIRTIO_MMIO_DRV_FEAT_SEL,0);
        virtio_write(VIRTIO_MMIO_DRV_FEATURES,feature);

        virtio_write(VIRTIO_MMIO_GUEST_PAGE_SIZE,4096);

        virtio_write(VIRTIO_MMIO_QUEUE_SEL,0);
        if(virtio_read(VIRTIO_MMIO_QUEUE_PFN)!=0){
            panic("queue 0 has been used!\n");
        }

        uint32_t maxnum=virtio_read(VIRTIO_MMIO_QUEUE_NUM_MAX);
        if(maxnum==0 || maxnum<VIRTQ_NUM){
            panic("queue max too small!\n");
        }
        virtio_write(VIRTIO_MMIO_QUEUE_NUM,VIRTQ_NUM);
        virtio_write(VIRTIO_MMIO_QUEUE_ALIGN,4096);
        virtio_write(VIRTIO_MMIO_QUEUE_PFN,(uint32_t)(desc_pa>>12));
    }

    else{
        virtio_write(VIRTIO_MMIO_DEV_FEAT_SEL,0);
        (void)virtio_read(VIRTIO_MMIO_DEV_FEATURES);
        virtio_write(VIRTIO_MMIO_DRV_FEAT_SEL,0);
        virtio_write(VIRTIO_MMIO_DRV_FEATURES,0);

        virtio_write(VIRTIO_MMIO_DEV_FEAT_SEL,1);

        uint32_t feat_high=virtio_read(VIRTIO_MMIO_DEV_FEATURES);
        if(!(feat_high & VIRTIO_F_VERSION_1_HI)){
            panic("missing virtio_f_version_1!\n");
        }
        virtio_write(VIRTIO_MMIO_DRV_FEAT_SEL,1);
        virtio_write(VIRTIO_MMIO_DRV_FEATURES,VIRTIO_F_VERSION_1_HI);

        status|=VIRTIO_STATUS_FEATURES_OK;
        virtio_write(VIRTIO_MMIO_STATUS,status);
        if(!(virtio_read(VIRTIO_MMIO_STATUS) & VIRTIO_STATUS_FEATURES_OK))panic("features negotiation failed!\n");
        
        virtio_write(VIRTIO_MMIO_QUEUE_SEL,0);
        uint32_t maxnum=virtio_read(VIRTIO_MMIO_QUEUE_NUM_MAX);
        if(maxnum==0 || maxnum<VIRTQ_NUM){
            panic("queue max too small!\n");
        }

        virtio_write(VIRTIO_MMIO_QUEUE_NUM,VIRTQ_NUM);
        virtio_write(VIRTIO_MMIO_QUEUE_DESC_LO,(uint32_t)(desc_pa & 0xffffffffUL));
        virtio_write(VIRTIO_MMIO_QUEUE_DESC_HI,(uint32_t)(desc_pa>>32));
        virtio_write(VIRTIO_MMIO_QUEUE_AVAIL_LO,(uint32_t)(avail_pa & 0xffffffffUL));
        virtio_write(VIRTIO_MMIO_QUEUE_AVAIL_HI,(uint32_t)(avail_pa>>32));
        virtio_write(VIRTIO_MMIO_QUEUE_USED_LO,(uint32_t)(used_pa & 0xffffffffUL));
        virtio_write(VIRTIO_MMIO_QUEUE_USED_HI,(uint32_t)(used_pa>>32));
        virtio_write(VIRTIO_MMIO_QUEUE_READY,1);
    }

    virtio_desc=virtio_mem.desc;
    virtio_avail=&virtio_mem.avail;
    virtio_used=&virtio_mem.used;
    last_used_idx=0;

    status|=VIRTIO_STATUS_DRIVER_OK;
    virtio_write(VIRTIO_MMIO_STATUS,status);
    uint64_t cap_low=virtio_read(VIRTIO_MMIO_CONFIG);
    uint64_t cap_high=virtio_read(VIRTIO_MMIO_CONFIG+4);
    disk_sectors=cap_low | (cap_high<<32);

}

int virtio_blk_rw(uint64_t sector,void *buf,int ifwrite){
    if(!buf || (uint64_t)buf<KERNEL_OFFSET){
        panic("virtio_blk_rw:invalid kernel buffer %p\n",buf);
    }
    if(sector>=disk_sectors)return -EINVAL;

    uint64_t oldsie=intr_save();

    blk_req.type=ifwrite?VIRTIO_BLK_T_OUT:VIRTIO_BLK_T_IN;
    blk_req.sector=sector;
    blk_req.reserved=0;
    blk_status=0xff;

    virtio_desc[0].addr=(uint64_t)&blk_req-KERNEL_OFFSET;
    virtio_desc[0].len=sizeof(blk_req);
    virtio_desc[0].next=1;
    virtio_desc[0].flag=VIRTQ_DESC_F_NEXT;

    virtio_desc[1].addr=(uint64_t)buf-KERNEL_OFFSET;
    virtio_desc[1].len=512;
    virtio_desc[1].next=2;
    virtio_desc[1].flag=VIRTQ_DESC_F_NEXT | (ifwrite?0:VIRTQ_DESC_F_WRITE);//这个工作过程和os这边反着来，是看设备那边的

    virtio_desc[2].addr=(uint64_t)&blk_status-KERNEL_OFFSET;
    virtio_desc[2].len=1;
    virtio_desc[2].next=0;
    virtio_desc[2].flag=VIRTQ_DESC_F_WRITE;

    virtio_avail->ring[virtio_avail->idx%VIRTQ_NUM]=0;
    __asm__ volatile("fence rw, rw":::"memory");
    virtio_avail->idx++;
    __asm__ volatile("fence rw, rw":::"memory");

    virtio_write(VIRTIO_MMIO_QUEUE_NOTIFY,0);

    while(virtio_used->idx==last_used_idx){
        __asm__ volatile("":::"memory");
    }
    __asm__ volatile("fence rw, rw":::"memory");
    last_used_idx++;

    uint32_t int_status=virtio_read(VIRTIO_MMIO_INT_STATUS);//清中断
    if(int_status){
        virtio_write(VIRTIO_MMIO_INT_ACK,int_status);//把对应位清零
    }

    int ret=(blk_status==0)?0:-EIO;
    intr_restore(oldsie);
    return ret;
}

uint64_t virtio_blk_get_sectors(void){
    return disk_sectors;
}

int virtio_blk_read_sector(uint64_t sector,void *buf){
    return virtio_blk_rw(sector,buf,0);
}

int virtio_blk_write_sector(uint64_t sector,const void *buf){
    return virtio_blk_rw(sector,(void *)buf,1);
}