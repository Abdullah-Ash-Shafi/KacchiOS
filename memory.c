/* memory.c - First-Fit singly linked list heap memory manager */
#include "memory.h"
#include "serial.h"
#include "io.h"

/* Symbol provided by link.ld marking the page-aligned end of the kernel */
extern uint8_t __kernel_end[];

static mem_block_t* heap_head = NULL;
static uint32_t heap_start = 0;
static uint32_t heap_end = 0;
static uint8_t heap_initialized = 0;

/* Round value up to the next multiple of align (align must be a power of 2) */
static inline size_t align_up(size_t value, size_t align) {
    return (value + (align - 1U)) & ~(align - 1U);
}

/* Aligned size of the block header so every payload stays aligned */
static inline size_t header_size(void) {
    return align_up(sizeof(mem_block_t), HEAP_ALIGNMENT);
}

/* Split a free block if the leftover tail can hold a new header + MIN_BLOCK_SIZE */
static void split_block(mem_block_t* block, size_t aligned_size) {
    size_t hdr = header_size();

    if (block->size >= aligned_size &&
        (block->size - aligned_size) >= (hdr + MIN_BLOCK_SIZE)) {
        mem_block_t* next_free = (mem_block_t*)((uint8_t*)block + hdr + aligned_size);
        next_free->magic = MEM_BLOCK_MAGIC;
        next_free->size = block->size - aligned_size - hdr;
        next_free->is_free = 1;
        next_free->reserved[0] = 0;
        next_free->reserved[1] = 0;
        next_free->reserved[2] = 0;
        next_free->next = block->next;

        block->size = aligned_size;
        block->next = next_free;
    }
}

/* Merge adjacent free blocks forward and backward to keep one contiguous free region */
static void coalesce_blocks(mem_block_t* prev, mem_block_t* block) {
    size_t hdr = header_size();

    /* Merge forward with any physically adjacent free blocks */
    while (block->next != NULL && block->next->is_free) {
        mem_block_t* next = block->next;
        if (next->magic != MEM_BLOCK_MAGIC) {
            break;
        }
        if ((uint8_t*)block + hdr + block->size != (uint8_t*)next) {
            break;
        }

        block->size += hdr + next->size;
        block->next = next->next;
        next->magic = 0;
    }

    /* Merge backward if the preceding block is free and physically adjacent */
    if (prev != NULL && prev->is_free && prev->magic == MEM_BLOCK_MAGIC) {
        if ((uint8_t*)prev + hdr + prev->size == (uint8_t*)block) {
            prev->size += hdr + block->size;
            prev->next = block->next;
            block->magic = 0;
        }
    }
}

void mem_init(void) {
    uint32_t raw_start = (uint32_t)__kernel_end;
    size_t hdr = header_size();

    heap_head = NULL;
    heap_start = 0;
    heap_end = 0;
    heap_initialized = 0;

    /* Ensure __kernel_end lies strictly within usable 64 MB physical RAM */
    if (raw_start >= PHYS_RAM_END) {
        return;
    }

    /* Align heap start upward without risking uint32_t overflow near PHYS_RAM_END */
    uint32_t rem = raw_start & (HEAP_ALIGNMENT - 1U);
    uint32_t pad = (rem == 0U) ? 0U : (HEAP_ALIGNMENT - rem);
    if (pad >= PHYS_RAM_END - raw_start) {
        return;
    }

    uint32_t start = raw_start + pad;
    uint32_t available = PHYS_RAM_END - start;

    if (available < hdr + MIN_BLOCK_SIZE) {
        return;
    }

    /* Reserve 16 MB if available, otherwise clamp safely to remaining RAM */
    uint32_t total_size = (available >= DEFAULT_HEAP_SIZE) ? DEFAULT_HEAP_SIZE : available;
    total_size &= ~(HEAP_ALIGNMENT - 1U);

    if (total_size < hdr + MIN_BLOCK_SIZE) {
        return;
    }

    heap_start = start;
    heap_end = start + total_size;

    heap_head = (mem_block_t*)heap_start;
    heap_head->magic = MEM_BLOCK_MAGIC;
    heap_head->size = total_size - hdr;
    heap_head->is_free = 1;
    heap_head->reserved[0] = 0;
    heap_head->reserved[1] = 0;
    heap_head->reserved[2] = 0;
    heap_head->next = NULL;

    heap_initialized = 1;
}

void* kmalloc(size_t size) {
    uint32_t flags = irq_save();

    if (!heap_initialized || size == 0U) {
        irq_restore(flags);
        return NULL;
    }

    /* Prevent integer overflow when rounding size up to HEAP_ALIGNMENT */
    if (size > ((size_t)-1) - (HEAP_ALIGNMENT - 1U)) {
        irq_restore(flags);
        return NULL;
    }

    size_t aligned_size = align_up(size, HEAP_ALIGNMENT);
    size_t hdr = header_size();

    /* Reject sizes larger than the maximum possible payload in this heap */
    if (aligned_size > (heap_end - heap_start) - hdr) {
        irq_restore(flags);
        return NULL;
    }

    /* First-Fit scan through blocks in physical memory order */
    mem_block_t* curr = heap_head;
    while (curr != NULL) {
        if (curr->magic != MEM_BLOCK_MAGIC) {
            irq_restore(flags);
            return NULL;
        }

        if (curr->is_free && curr->size >= aligned_size) {
            split_block(curr, aligned_size);
            curr->is_free = 0;
            void* result = (void*)((uint8_t*)curr + hdr);
            irq_restore(flags);
            return result;
        }

        curr = curr->next;
    }

    irq_restore(flags);
    return NULL;
}

void kfree(void* ptr) {
    uint32_t flags = irq_save();

    if (!heap_initialized || ptr == NULL) {
        irq_restore(flags);
        return;
    }

    size_t hdr = header_size();
    uint32_t payload_addr = (uint32_t)ptr;

    /* Reject pointers outside the heap payload bounds or not properly aligned */
    if (payload_addr < heap_start + hdr || payload_addr >= heap_end) {
        irq_restore(flags);
        return;
    }
    if ((payload_addr & (HEAP_ALIGNMENT - 1U)) != 0U) {
        irq_restore(flags);
        return;
    }

    mem_block_t* block = (mem_block_t*)(payload_addr - hdr);
    if (block->magic != MEM_BLOCK_MAGIC) {
        irq_restore(flags);
        return;
    }

    /* Verify block is an active node in the list and find its predecessor */
    mem_block_t* prev = NULL;
    mem_block_t* curr = heap_head;
    while (curr != NULL && curr != block) {
        if (curr->magic != MEM_BLOCK_MAGIC) {
            irq_restore(flags);
            return;
        }
        prev = curr;
        curr = curr->next;
    }

    if (curr == NULL) {
        irq_restore(flags);
        return;
    }

    /* Guard against double-free attempts */
    if (block->is_free) {
        irq_restore(flags);
        return;
    }

    block->is_free = 1;
    coalesce_blocks(prev, block);
    irq_restore(flags);
}

void mem_stats(uint32_t* total_free, uint32_t* total_used) {
    uint32_t flags = irq_save();
    uint32_t free_bytes = 0;
    uint32_t used_bytes = 0;

    if (heap_initialized) {
        mem_block_t* curr = heap_head;
        while (curr != NULL) {
            if (curr->magic != MEM_BLOCK_MAGIC) {
                break;
            }
            if (curr->is_free) {
                free_bytes += curr->size;
            } else {
                used_bytes += curr->size;
            }
            curr = curr->next;
        }
    }

    irq_restore(flags);

    if (total_free != NULL) {
        *total_free = free_bytes;
    }
    if (total_used != NULL) {
        *total_used = used_bytes;
    }
}

void mem_dump(void) {
    uint32_t flags = irq_save();

    if (!heap_initialized) {
        irq_restore(flags);
        serial_puts("[mem] Heap not initialized\n");
        return;
    }

    serial_puts("[mem] Heap bounds: ");
    serial_put_hex(heap_start);
    serial_puts(" - ");
    serial_put_hex(heap_end);
    serial_puts("\n");

    mem_block_t* curr = heap_head;
    uint32_t idx = 0;
    while (curr != NULL) {
        serial_puts("  #");
        serial_put_dec(idx++);
        serial_puts(" hdr=");
        serial_put_hex((uint32_t)curr);
        serial_puts(" payload=");
        serial_put_hex((uint32_t)((uint8_t*)curr + header_size()));
        serial_puts(" size=");
        serial_put_dec(curr->size);
        serial_puts(curr->is_free ? " [FREE]\n" : " [USED]\n");
        curr = curr->next;
    }

    irq_restore(flags);
}
