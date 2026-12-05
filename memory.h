/* memory.h - Dynamic heap memory manager interface */
#ifndef MEMORY_H
#define MEMORY_H

#include "types.h"

/* Physical memory limit matching QEMU's -m 64M configuration */
#define PHYS_RAM_END       0x04000000U

/* Reserve a 16 MB heap starting right after __kernel_end */
#define DEFAULT_HEAP_SIZE  (16U * 1024U * 1024U)

/* Minimum 8-byte alignment for block metadata and returned pointers */
#define HEAP_ALIGNMENT     8U
#define MIN_BLOCK_SIZE     8U

/* Signature stored in each header to catch invalid frees and corruption */
#define MEM_BLOCK_MAGIC    0x4B4D454DU  /* "KMEM" */

/* Header placed immediately before each block's payload in physical RAM */
typedef struct mem_block {
    uint32_t magic;            /* Validation magic number */
    size_t size;               /* Payload size in bytes (excluding header) */
    uint8_t is_free;           /* 1 = available, 0 = allocated */
    uint8_t reserved[3];       /* Explicit padding to keep struct 16 bytes */
    struct mem_block* next;    /* Next block in physical memory order */
} mem_block_t;

void mem_init(void);
void* kmalloc(size_t size);
void kfree(void* ptr);
void mem_stats(uint32_t* total_free, uint32_t* total_used);
void mem_dump(void);

#endif
