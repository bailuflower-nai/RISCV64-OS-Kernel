#pragma once

#define HEAP_MAGIC 0x4b484541
#define KERNEL_HEAP_SIZE (4096UL*4096UL)

typedef struct heap_head{
    uint32_t magic;//防止内存泄露被踩坏
    uint32_t if_free;
    uint64_t size;
    struct heap_head *pre;
    struct heap_head *next;
}heaphead;

void kernel_heap_init(void);
void * kernel_malloc(uint64_t req_size);
void kernel_free(void *ptr);
void * kernel_kzalloc(uint64_t req_size);
void * kernel_realloc(void *ptr,uint64_t new_size);