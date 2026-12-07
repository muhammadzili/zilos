#pragma once

#include "utils/types.hpp"

namespace Memory {

struct Frame {
    bool used;
    uint32_t next;
};

class PMM {
public:
    static const uint32_t FRAME_SIZE = 4096;
    static const uint32_t MAX_FRAMES = 32768; // tracks up to 128 MB

    /**
     * @param mem_size_kb        total RAM in KB (from multiboot)
     * @param reserved_end_addr  everything below this physical address is kept
     *                           for the kernel image / low memory / BIOS
     */
    static void initialize(uint32_t mem_size_kb, uint32_t reserved_end_addr);

    static void* allocate_frame();
    static void free_frame(void* frame);

    /// mark a physical range as in use (heap arena, MMIO, page tables, ...)
    static void reserve_region(uint32_t start, uint32_t end);

    static uint32_t get_total_frames();
    static uint32_t get_free_frames();
    static uint32_t get_used_frames();

    /// bytes of physical RAM the PMM is tracking
    static uint32_t get_tracked_bytes();
};

struct BlockHeader {
    uint32_t size;
    bool free;
    BlockHeader* next;
};

class Heap {
public:
    // Real physical RAM (below 8 MB), not the old 0xC0000000 which simply did
    // not exist because paging was never enabled - every write went nowhere.
    static const uint32_t HEAP_START = 0x00400000; // 4 MB mark
    static const uint32_t HEAP_SIZE = 0x00100000;  // 1 MB arena

    static void initialize();
    static void* allocate(uint32_t size);
    static void free(void* ptr);
    static uint32_t get_used();
    static uint32_t get_free();
    static uint32_t get_size();
    static bool is_ready();
};

}

void* operator new(uint32_t size);
void operator delete(void* ptr);
void* operator new[](uint32_t size);
void operator delete[](void* ptr);
