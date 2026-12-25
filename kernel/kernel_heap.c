#include "kernel.h"

uint64_t heap_begin_addr;
heaphead *header=NULL;

void kernel_heap_init(void){
    if(!ifaligned(heap_begin_addr,16UL) || !ifaligned(sizeof(heaphead),16UL))panic("kernel_heap_init:unaligned heap or header!\n");
    header=(heaphead *)heap_begin_addr;
    header->magic=HEAP_MAGIC;
    header->if_free=1;
    header->size=KERNEL_HEAP_SIZE-sizeof(heaphead);
    header->next=NULL;
    header->pre=NULL;
}

void * kernel_malloc(uint64_t req_size){
    if(req_size==0 || req_size>KERNEL_HEAP_SIZE)return NULL;

    uint64_t aligned_size=align_up(req_size,16UL);

    uint64_t old_sie=intr_save();
    heaphead *cur=header;
    while(cur){
        if(cur->magic!=HEAP_MAGIC)panic("kernel_heap_corruption_in_malloc!\n");
        if(cur->if_free==1 && cur->size>=aligned_size){
            if(cur->size>=aligned_size+sizeof(heaphead)+16){
                heaphead *newnode=(heaphead *)((uint8_t *)(cur+1)+aligned_size);
                newnode->next=cur->next;
                newnode->pre=cur;
                newnode->magic=HEAP_MAGIC;
                newnode->if_free=1;
                newnode->size=cur->size-aligned_size-sizeof(heaphead);
                if(cur->next){
                    cur->next->pre=newnode;
                }
                cur->next=newnode;
                cur->size=aligned_size;
            }
            cur->if_free=0;
            intr_restore(old_sie);
            return (void *)(cur+1);
        }
        cur=cur->next;
    }
    intr_restore(old_sie);
    return NULL;
}

void kernel_free(void *ptr){
    if(!ptr)return;
    uint64_t addr=(uint64_t)ptr;
    if(addr<heap_begin_addr+sizeof(heaphead) || addr>=heap_begin_addr+KERNEL_HEAP_SIZE){
        panic("kernel_free:pointer out of heap range!\n");
    }
    if(!ifaligned(addr,16UL))panic("unaligned ptr in kernel_heap_free!\n");
    uint64_t old_sie=intr_save();

    heaphead *cur=(heaphead *)addr-1;
    if(cur->magic!=HEAP_MAGIC)panic("kernel_heap_corruption_in_free!\n");
    if(cur->if_free)panic("kernel_free:double_free!\n");
    cur->if_free=1;
    if(cur->next && cur->next->if_free){
        heaphead *next_block=cur->next;
        if(next_block->magic!=HEAP_MAGIC)panic("kernel_heap_corruption_in_free!\n");
        cur->size+=sizeof(heaphead)+next_block->size;
        cur->next=next_block->next;
        if(next_block->next){
            next_block->next->pre=cur;
        }
        next_block->magic=0;
    }
    if(cur->pre && cur->pre->if_free){
        heaphead *pre_block=cur->pre;
        if(pre_block->magic!=HEAP_MAGIC)panic("kernel_heap_corruption_in_free!\n");
        pre_block->size+=sizeof(heaphead)+cur->size;
        pre_block->next=cur->next;
        if(cur->next){
            cur->next->pre=pre_block;
        }
        cur->magic=0;
    }
    intr_restore(old_sie);
}

void * kernel_kzalloc(uint64_t req_size){
    void *ptr=kernel_malloc(req_size);
    if(!ptr)return NULL;
    memset(ptr,0,req_size);
    return ptr;
}

void * kernel_realloc(void *ptr,uint64_t new_size){
    if(!ptr)return kernel_malloc(new_size);
    if(new_size==0){
        kernel_free(ptr);
        return NULL;
    }
    uint64_t addr=(uint64_t)ptr;
    if(addr<heap_begin_addr+sizeof(heaphead) || addr>=heap_begin_addr+KERNEL_HEAP_SIZE || !ifaligned(addr,16UL)){
        panic("kernel_realloc:invalid pointer!\n");
    }
    heaphead *cur=(heaphead *)addr-1;
    if(cur->magic!=HEAP_MAGIC || cur->if_free)panic("kernel_realloc:corrupted or freed block!\n");
    if(cur->size>=new_size)return ptr;
    void *new_ptr=kernel_malloc(new_size);
    if(!new_ptr)return NULL;
    memcpy(new_ptr,ptr,cur->size);
    kernel_free(ptr);
    return new_ptr;
}

