#include "buddy.h"
#include <stdint.h>
#include <stdlib.h>

#define MAX_RANK 16
#define PAGE_SIZE 4096

/* Only block starts have a nonzero rank: positive free, negative allocated. */
struct page_info {
    int rank, next, prev;
};
static struct page_info *pages;
static uintptr_t base;
static int page_count;
static int heads[MAX_RANK + 1], counts[MAX_RANK + 1];

static void add_free(int index, int rank) {
    pages[index].rank = rank;
    pages[index].prev = -1;
    pages[index].next = heads[rank];
    if (heads[rank] != -1) pages[heads[rank]].prev = index;
    heads[rank] = index;
    ++counts[rank];
}

static void remove_free(int index, int rank) {
    int prev = pages[index].prev, next = pages[index].next;
    if (prev != -1) pages[prev].next = next;
    else heads[rank] = next;
    if (next != -1) pages[next].prev = prev;
    pages[index].rank = 0;
    --counts[rank];
}

static int page_index(void *p) {
    uintptr_t address = (uintptr_t)p;
    if (!pages || address < base) return -1;
    uintptr_t offset = address - base;
    if (offset % PAGE_SIZE || offset / PAGE_SIZE >= (uintptr_t)page_count)
        return -1;
    return (int)(offset / PAGE_SIZE);
}

int init_page(void *p, int pgcount) {
    if (!p || pgcount <= 0 ||
        (uintptr_t)pgcount > (UINTPTR_MAX - (uintptr_t)p) / PAGE_SIZE ||
        (size_t)pgcount > SIZE_MAX / sizeof(*pages)) return -EINVAL;
    struct page_info *new_pages = calloc((size_t)pgcount, sizeof(*pages));
    if (!new_pages) return -ENOSPC;
    free(pages);
    pages = new_pages;
    base = (uintptr_t)p;
    page_count = pgcount;
    for (int rank = 1; rank <= MAX_RANK; ++rank) {
        heads[rank] = -1;
        counts[rank] = 0;
    }
    /* Decompose even a non-power-of-two pool into aligned buddy blocks. */
    int end = pgcount;
    while (end > 0) {
        int rank = 1, size = 1;
        while (rank < MAX_RANK && end % (size * 2) == 0) {
            ++rank;
            size *= 2;
        }
        end -= size;
        add_free(end, rank);
    }
    return OK;
}

void *alloc_pages(int rank) {
    if (rank < 1 || rank > MAX_RANK) return ERR_PTR(-EINVAL);
    if (!pages) return ERR_PTR(-ENOSPC);
    int available = rank;
    while (available <= MAX_RANK && heads[available] == -1) ++available;
    if (available > MAX_RANK) return ERR_PTR(-ENOSPC);
    int index = heads[available];
    remove_free(index, available);
    while (available > rank) {
        --available;
        add_free(index + (1 << (available - 1)), available);
    }
    pages[index].rank = -rank;
    return (void *)(base + (uintptr_t)index * PAGE_SIZE);
}

int return_pages(void *p) {
    int index = page_index(p);
    if (index < 0 || pages[index].rank >= 0) return -EINVAL;
    int rank = -pages[index].rank;
    pages[index].rank = 0;
    while (rank < MAX_RANK) {
        int buddy = index ^ (1 << (rank - 1));
        if (buddy >= page_count || pages[buddy].rank != rank) break;
        remove_free(buddy, rank);
        if (buddy < index) index = buddy;
        ++rank;
    }
    add_free(index, rank);
    return OK;
}

int query_ranks(void *p) {
    int index = page_index(p);
    if (index < 0) return -EINVAL;
    for (int rank = 1; rank <= MAX_RANK; ++rank) {
        int start = index & ~((1 << (rank - 1)) - 1);
        if (pages[start].rank == rank || pages[start].rank == -rank)
            return rank;
    }
    return -EINVAL;
}

int query_page_counts(int rank) {
    if (rank < 1 || rank > MAX_RANK) return -EINVAL;
    return counts[rank];
}
