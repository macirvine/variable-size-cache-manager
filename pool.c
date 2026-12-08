#include "cachelab.h"
#include <stdio.h>
#include <stdlib.h>

/* ---------- Provided pointer and alignment helpers ---------- */

static inline size_t round_up(size_t val, size_t align) {
    return (val + align - 1) & ~(align - 1);
}

static inline block_header_t *header_from_payload(void *payload) {
    return (block_header_t *)((unsigned char *)payload - HEADER_SIZE);
}

static inline void *payload_from_header(block_header_t *h) {
    return (void *)((unsigned char *)h + HEADER_SIZE);
}

#define UNFINISHED(name) do { \
    fprintf(stderr, "TODO pool.c: implement %s\n", name); \
    exit(EXIT_FAILURE); \
} while (0)

/* ---------- Provided pool initialization ---------- */

int pool_init(memory_pool_t *pool, size_t size, alloc_policy_t policy) {
    if (size < MIN_BLOCK_SIZE)
        return -1;

    pool->bytes = (unsigned char *)malloc(size);
    if (!pool->bytes)
        return -1;

    block_header_t *first = (block_header_t *)pool->bytes;
    first->size = size - HEADER_SIZE;
    first->free = 1;
    first->next = NULL;
    pool->blocks = first;
    pool->size = size;
    pool->policy = policy;
    return 0;
}

/* ---------- Student work: search the embedded block list ---------- */

static block_header_t *first_fit(memory_pool_t *pool, size_t requested) {
    for (block_header_t *cur = pool->blocks; cur; cur = cur->next) {
        if (cur->free && cur->size >= requested) {
            return cur;
        }
    }
    return NULL;
}

static block_header_t *best_fit(memory_pool_t *pool, size_t requested) {
    block_header_t *best = NULL;
    for (block_header_t *cur = pool->blocks; cur; cur = cur->next) {
        if (cur->free && cur->size >= requested && (!best || cur->size < best->size)) {
            best = cur;
        }
    }
    return best;
}

/* ---------- Student work: carve a second header inside the pool ---------- */

static void split_if_possible(block_header_t *block, size_t requested) {
    if (requested > SIZE_MAX - (HEADER_ALIGNMENT - 1)) {
        return;
    }

    size_t phys = round_up(requested, HEADER_ALIGNMENT);
    if (phys > block->size || block->size - phys < MIN_BLOCK_SIZE) {
        return;
    }

    block_header_t *remainder = (block_header_t *)
    ((unsigned char *)payload_from_header(block) + phys);
    remainder->size = block->size - phys - HEADER_SIZE;
    remainder->free = 1; //set the remainder to be free for use by policy
    remainder->next = block->next; // set the next physical block after the newly assigned one
    block->size = phys; // set size to what was found from the original calculation
    block->next = remainder; //since we break up block, make the immediate remainder after get pointed to
}

/* ---------- Student work: select, split and occupy ---------- */

void *pool_try_alloc(memory_pool_t *pool, size_t requested) {
    block_header_t *block;
    if (pool->policy == ALLOC_FIRST_FIT) {
        block = first_fit(pool, requested);
    }
    else {
        block = best_fit(pool, requested);
    }
    if (!block) {
        return NULL;
    }
    split_if_possible(block, requested);
    block->free = 0;
    return payload_from_header(block);
}

/* ---------- Student work: free and coalesce ---------- */

void pool_free(memory_pool_t *pool, void *payload, event_context_t *ev) {
    if (!payload) {
        return;
    }
    block_header_t *block = header_from_payload(payload);
    block->free = 1;

    if (block->next && block->next->free) {
        block_header_t *successor = block->next; //make successor the next block
        block->size += HEADER_SIZE + successor->size; //add curr size to successor size to coalesce
        block->next = successor->next; //make successor's next become coalesced's next
        output_event(ev, "COALESCE req=%zu client=%zu addr=%zu size=%zu", ev->req_seq,
            ev->client_id, pool_offset(pool, payload_from_header(block)), block->size);
    }
    block_header_t *prev = NULL;
    for (block_header_t *cur = pool->blocks; cur && cur != block; cur = cur->next) {
        prev = cur; //shifting all blocks back one to account for coalescence
    }
    if (prev && prev->free) {
        prev->size += HEADER_SIZE + block->size; //coalesce behind
        prev->next = block->next;
        output_event(ev, "COALESCE req=%zu client=%zu addr=%zu size=%zu",
            ev->req_seq, ev->client_id, pool_offset(pool, payload_from_header(prev)), prev->size);
    }
}

/* ---------- Provided inspection and teardown ---------- */

size_t pool_offset(memory_pool_t *pool, void *payload) {
    return (size_t)((unsigned char *)payload - pool->bytes);
}

size_t pool_payload_capacity(void *payload) {
    block_header_t *h = header_from_payload(payload);
    return h->size;
}

void pool_inspect(memory_pool_t *pool, size_t *free_payload,
                  size_t *free_blocks, size_t *largest_free) {
    *free_payload = 0;
    *free_blocks = 0;
    *largest_free = 0;
    block_header_t *cur = pool->blocks;
    while (cur) {
        if (cur->free) {
            (*free_blocks)++;
            *free_payload += cur->size;
            if (cur->size > *largest_free)
                *largest_free = cur->size;
        }
        cur = cur->next;
    }
}

void print_pool(memory_pool_t *pool) {
    fprintf(stderr, "Pool %p size=%zu\n", (void *)pool->bytes, pool->size);
    block_header_t *cur = pool->blocks;
    while (cur) {
        fprintf(stderr, "  block=%p size=%zu free=%d next=%p\n",
                (void *)cur, cur->size, cur->free, (void *)cur->next);
        cur = cur->next;
    }
}

void pool_destroy(memory_pool_t *pool) {
    free(pool->bytes);
    pool->bytes = NULL;
    pool->blocks = NULL;
}
