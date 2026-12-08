#include "cachelab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* ---------- Provided event output ---------- */

void output_event(event_context_t *ev, const char *fmt, ...) {
    (void)ev;
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

#define UNFINISHED(name) do { \
    fprintf(stderr, "TODO cache.c: implement %s\n", name); \
    exit(EXIT_FAILURE); \
} while (0)

/* ---------- Student work: select a victim, but do not remove it ---------- */

cache_entry_t *evict_fifo_select(cache_t *cache) {
    return cache->policy_head;
}

cache_entry_t *evict_clock_select(cache_t *cache) {
    if (!cache->policy_head) {
        return NULL;
    }
    for (;;) {
        cache_entry_t *candidate = cache->clock_hand;
        cache->clock_hand = policy_successor(cache, candidate);
        if (!candidate->reference_bit) {
            return candidate;
        }
        candidate->reference_bit = 0;
    }
}

/* ---------- Provided transaction: evict one selected active entry ---------- */

static void evict_one(cache_t *cache, cache_entry_t *victim, event_context_t *ev) {
    output_event(ev, "EVICT req=%zu client=%d key=%s addr=%zu size=%zu",
                 ev->req_seq, ev->client_id, victim->key,
                 pool_offset(&cache->pool, victim->payload),
                 victim->requested_size);

    index_remove(cache, victim);
    policy_remove(cache, victim);
    cache->occupancy -= victim->requested_size;
    cache->evictions++;
    pool_free(&cache->pool, victim->payload, ev);
}

/* ---------- Student work: GET request ---------- */

void handle_get(cache_t *cache, request_t *req, event_context_t *ev) {
    cache_entry_t *entry = index_find(cache, req->key);
    if (entry) {
        entry->reference_bit = 1;
        cache->hits++;
        output_event(ev, "HIT req=%zu client=%d key=%s addr=%zu size=%zu",
            ev->req_seq, ev->client_id, req->key, pool_offset(&cache->pool, entry->payload),
            entry->requested_size);
    }
    else {
        cache->misses++;
        output_event(ev, "MISS req=%zu client=%d key=%s", ev->req_seq, ev->client_id, req->key);
    }
}

/* ---------- Student work: PUT, update and eviction retry ---------- */

void handle_put(cache_t *cache, request_t *req, event_context_t *ev) {

    output_event(ev,"PUT req=%zu client=%d key=%s size=%zu",
        ev->req_seq, ev->client_id, req->key, req->size);
    if (req->size > cache->pool.size - HEADER_SIZE) {
        cache->rejects++;
        output_event(ev, "REJECT req=%zu client=%d key=%s size=%zu",
            ev->req_seq, ev->client_id, req->key, req->size);
        return;
    }
    cache_entry_t *old_entry = index_find(cache, req->key);
    if (old_entry) {
        output_event(ev, "UPDATE req=%zu client=%d key=%s old_size=%zu new_size=%zu",
            ev->req_seq, ev->client_id, req->key, old_entry->requested_size, req->size);
        index_remove(cache, old_entry);
        policy_remove(cache, old_entry);
        cache->occupancy -= old_entry->requested_size;
        pool_free(&cache->pool, old_entry->payload, ev);
    }
    void *payload = pool_try_alloc(&cache->pool, req->size);
    while (!payload) {
        cache_entry_t *vic;
        if (cache->eviction_policy == EVICT_FIFO) {
            vic = evict_fifo_select(cache);
        }
        else {
            vic = evict_clock_select(cache);
        }
        evict_one(cache, vic, ev);
        payload = pool_try_alloc(&cache->pool, req->size);
    }

    cache_entry_t *entry = &req->entry_storage;
    memset(entry, 0, sizeof(*entry));
    strcpy(entry->key, req->key);
    entry->requested_size = req->size;
    entry->payload = payload;
    entry->reference_bit = 1;
    index_insert(cache, entry);
    policy_append(cache, entry);
    cache->occupancy += req->size;
    output_event(ev, "ALLOC req=%zu client=%d key=%s addr=%zu size=%zu",
        ev->req_seq, ev->client_id, entry->key, pool_offset(&cache->pool, payload), entry->requested_size);
}
