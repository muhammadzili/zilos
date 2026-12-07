#include "kernel/memory.hpp"
#include "drivers/video/vga.hpp"
#include "kernel/log.hpp"

namespace Memory {

static Frame frames[PMM::MAX_FRAMES];
static uint32_t total_frames = 0;
static uint32_t free_frames = 0;
static uint32_t first_free = 0xFFFFFFFF;

// rebuild_free_list: walk the whole table, chain every free frame. O(n) but
// only runs at init / when we reserve a region, so it doesn't matter.
static void rebuild_free_list() {
    first_free = 0xFFFFFFFF;
    free_frames = 0;
    for (uint32_t i = total_frames; i-- > 0;) {
        frames[i].next = 0xFFFFFFFF;
        if (!frames[i].used) {
            frames[i].next = first_free;
            first_free = i;
            free_frames++;
        }
    }
}

void PMM::initialize(uint32_t mem_size_kb, uint32_t reserved_end_addr) {
    uint32_t mem_bytes = mem_size_kb * 1024;

    total_frames = mem_bytes / PMM::FRAME_SIZE;
    if (total_frames > PMM::MAX_FRAMES) total_frames = PMM::MAX_FRAMES;
    if (total_frames < 64) total_frames = 64; // never advertise less than 256 KB

    // start with everything used, then free what's above the reserved area
    for (uint32_t i = 0; i < total_frames; i++) {
        frames[i].used = true;
        frames[i].next = 0xFFFFFFFF;
    }

    // bottom 1 MB (IVT, BDA, VGA, EBDA) + the kernel image itself
    uint32_t reserve_end = reserved_end_addr;
    if (reserve_end < 0x100000) reserve_end = 0x100000;
    reserve_end = (reserve_end + PMM::FRAME_SIZE - 1) & ~(PMM::FRAME_SIZE - 1);

    uint32_t first_usable_frame = reserve_end / PMM::FRAME_SIZE;
    for (uint32_t i = first_usable_frame; i < total_frames; i++) {
        frames[i].used = false;
    }

    rebuild_free_list();

    // old bug: allocate_frame() happily handed out frame 0 (physical 0x0),
    // which is the real mode IVT. Now the low memory is always reserved.
    if (free_frames == 0) {
        VGA::println("PMM: WARNING - no free frames, RAM map is bogus?");
    }
}

void* PMM::allocate_frame() {
    while (first_free != 0xFFFFFFFF) {
        uint32_t idx = first_free;
        first_free = frames[idx].next;

        if (frames[idx].used) continue; // stale entry from a reserve_region()

        frames[idx].used = true;
        frames[idx].next = 0xFFFFFFFF;
        free_frames--;
        return (void*)(idx * PMM::FRAME_SIZE);
    }
    return 0;
}

void PMM::free_frame(void* frame) {
    uint32_t addr = (uint32_t)frame;
    uint32_t idx = addr / PMM::FRAME_SIZE;
    if (idx == 0 || idx >= total_frames) return; // keep frame 0 nailed down
    if (!frames[idx].used) return;

    frames[idx].used = false;
    frames[idx].next = first_free;
    first_free = idx;
    free_frames++;
}

void PMM::reserve_region(uint32_t start, uint32_t end) {
    uint32_t first = start / PMM::FRAME_SIZE;
    uint32_t last = (end + PMM::FRAME_SIZE - 1) / PMM::FRAME_SIZE;

    bool changed = false;
    for (uint32_t i = first; i < last && i < total_frames; i++) {
        if (!frames[i].used) {
            frames[i].used = true;
            changed = true;
        }
    }
    if (changed) rebuild_free_list();
}

uint32_t PMM::get_total_frames() { return total_frames; }
uint32_t PMM::get_free_frames() { return free_frames; }
uint32_t PMM::get_used_frames() { return total_frames - free_frames; }
uint32_t PMM::get_tracked_bytes() { return total_frames * PMM::FRAME_SIZE; }

static BlockHeader* heap_start = 0;
static BlockHeader* heap_end = 0;
static bool heap_ready = false;

void Heap::initialize() {
    heap_start = (BlockHeader*)Heap::HEAP_START;
    heap_start->size = 0;
    heap_start->free = false;
    heap_start->next = 0;

    // the dummy header occupies the first block, the arena starts after it
    heap_end = (BlockHeader*)((uint8_t*)heap_start + sizeof(BlockHeader));
    heap_ready = true;

    // tell the PMM this physical range belongs to the kernel heap so it never
    // gets handed out as a page frame
    PMM::reserve_region(Heap::HEAP_START, Heap::HEAP_START + Heap::HEAP_SIZE);
}

bool Heap::is_ready() { return heap_ready; }

void* Heap::allocate(uint32_t size) {
    if (!heap_ready || size == 0) return 0;

    // round up to 8 bytes so every block stays aligned
    size = (size + 7) & ~7u;

    BlockHeader* prev = heap_start;
    BlockHeader* curr = heap_start->next;

    while (curr) {
        if (curr->free && curr->size >= size) {
            if (curr->size > size + sizeof(BlockHeader) + 32) {
                BlockHeader* new_block = (BlockHeader*)((uint8_t*)curr + sizeof(BlockHeader) + size);
                new_block->size = curr->size - size - sizeof(BlockHeader);
                new_block->free = true;
                new_block->next = curr->next;
                curr->size = size;
                curr->next = new_block;
            }
            curr->free = false;
            return (void*)((uint8_t*)curr + sizeof(BlockHeader));
        }
        prev = curr;
        curr = curr->next;
    }

    uint32_t needed = size + sizeof(BlockHeader);
    uint32_t used_bytes = (uint32_t)heap_end - Heap::HEAP_START;
    if (used_bytes + needed > Heap::HEAP_SIZE) return 0; // out of heap

    BlockHeader* new_block = heap_end;
    heap_end = (BlockHeader*)((uint8_t*)heap_end + needed);
    new_block->size = size;
    new_block->free = false;
    new_block->next = 0;
    prev->next = new_block;

    return (void*)((uint8_t*)new_block + sizeof(BlockHeader));
}

void Heap::free(void* ptr) {
    if (!heap_ready || !ptr) return;

    BlockHeader* block = (BlockHeader*)((uint8_t*)ptr - sizeof(BlockHeader));
    block->free = true;

    // coalesce adjacent free blocks
    BlockHeader* curr = heap_start->next;
    while (curr && curr->next) {
        if (curr->free && curr->next->free) {
            curr->size += sizeof(BlockHeader) + curr->next->size;
            curr->next = curr->next->next;
        } else {
            curr = curr->next;
        }
    }
}

// used = how much of the arena we have carved out. Simple and, unlike the old
// counter, it can not drift out of sync with reality.
uint32_t Heap::get_used() {
    if (!heap_ready) return 0;
    return (uint32_t)heap_end - Heap::HEAP_START;
}

uint32_t Heap::get_size() { return Heap::HEAP_SIZE; }

uint32_t Heap::get_free() {
    if (!heap_ready) return 0;
    return Heap::HEAP_SIZE - get_used();
}

}

void* operator new(uint32_t size) {
    return Memory::Heap::allocate(size);
}

void operator delete(void* ptr) {
    Memory::Heap::free(ptr);
}

void operator delete(void* ptr, uint32_t) {
    Memory::Heap::free(ptr);
}

void* operator new[](uint32_t size) {
    return Memory::Heap::allocate(size);
}

void operator delete[](void* ptr) {
    Memory::Heap::free(ptr);
}

void operator delete[](void* ptr, uint32_t) {
    Memory::Heap::free(ptr);
}
