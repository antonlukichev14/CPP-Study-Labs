#include "memory_allocator.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

constexpr std::size_t kAlignment = 8;
constexpr std::size_t kFsaPageBytes = 64 * 1024;
constexpr std::size_t kCoalescePageBytes = 16 * 1024 * 1024;
constexpr std::size_t kLargeThreshold = 10 * 1024 * 1024;
constexpr std::size_t kClassSizes[] = {16, 32, 64, 128, 256, 512};

std::size_t Align(std::size_t size) {
    return (size + kAlignment - 1) & ~(kAlignment - 1);
}

bool Contains(const void* base, std::size_t bytes, const void* pointer) {
    const auto start = reinterpret_cast<std::uintptr_t>(base);
    const auto address = reinterpret_cast<std::uintptr_t>(pointer);
    return address >= start && address - start < bytes;
}

void* AllocatePages(std::size_t bytes) {
    void* memory = VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (memory == nullptr) {
        throw std::bad_alloc();
    }
    return memory;
}

void ReleasePages(void* memory) noexcept {
    const BOOL released = VirtualFree(memory, 0, MEM_RELEASE);
    assert(released != 0 && "VirtualFree failed");
    (void)released;
}

std::size_t RoundToOsPage(std::size_t bytes) {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const std::size_t remainder = bytes % info.dwPageSize;
    const std::size_t padding = remainder == 0 ? 0 : info.dwPageSize - remainder;
    if (bytes > std::numeric_limits<std::size_t>::max() - padding) {
        throw std::bad_alloc();
    }
    return bytes + padding;
}

}  // namespace

struct MemoryAllocator::FreeNode {
    FreeNode* next;
};

struct alignas(8) MemoryAllocator::FsaPage {
    FsaPage* next = nullptr;
    FreeNode* free_head = nullptr;
    std::byte* blocks = nullptr;
    std::uint16_t* requested = nullptr;  // 0 means free, otherwise 1..512 bytes.
    std::size_t block_count = 0;
    std::size_t used_count = 0;
};

struct alignas(8) MemoryAllocator::Block {
    std::size_t size = 0;  // Payload capacity; the header is excluded.
    std::size_t requested = 0;
    Block* previous = nullptr;  // Physical neighbors, within one OS region.
    Block* next = nullptr;
    Block* free_previous = nullptr;  // Links in the common free-list.
    Block* free_next = nullptr;
    bool used = false;
};

struct alignas(8) MemoryAllocator::CoalescePage {
    CoalescePage* next = nullptr;
    Block* first = nullptr;
};

struct alignas(8) MemoryAllocator::LargeBlock {
    LargeBlock* next = nullptr;
    std::size_t bytes = 0;  // Complete OS region, including header and rounding.
    std::size_t requested = 0;
};

MemoryAllocator::~MemoryAllocator() {
    // Release still protects against leaking OS regions if destroy was omitted.
    ReleaseAll();
    assert(!initialized_ && "Call destroy() before the allocator destructor");
}

void MemoryAllocator::init() {
    assert(!initialized_ && "Allocator is already initialized");
    if (initialized_) {
        return;
    }
    try {
        for (std::size_t i = 0; i < 6; ++i) {
            pools_[i].block_size = kClassSizes[i];
            AddFsaPage(pools_[i]);
        }
        AddCoalescePage();
    } catch (...) {
        ReleaseAll();
        throw;
    }
    initialized_ = true;
}

void MemoryAllocator::destroy() {
    assert(initialized_ && "Call init() before destroy()");
    if (!initialized_) {
        return;
    }
    assert(!HasLiveBlocks() && "Cannot destroy allocator with live blocks");
    ReleaseAll();
    initialized_ = false;
}

void* MemoryAllocator::alloc(std::size_t size) {
    assert(initialized_ && "Call init() before alloc()");
    if (!initialized_) {
        throw std::logic_error("Allocator is not initialized");
    }
    if (size == 0) {
        size = 1;
    }
    for (auto& pool : pools_) {
        if (size <= pool.block_size) {
            return AllocateFsa(pool, size);
        }
    }
    return size <= kLargeThreshold ? AllocateCoalesce(size) : AllocateLarge(size);
}

void MemoryAllocator::free(void* pointer) {
    assert(initialized_ && "Call init() before free()");
    if (!initialized_ || pointer == nullptr) {
        return;
    }
    // Ownership is established before inspecting any allocation metadata.
    if (FreeFsa(pointer) || FreeCoalesce(pointer) || FreeLarge(pointer)) {
        return;
    }
    assert(false && "Pointer does not belong to this allocator");
}

MemoryAllocator::FsaPage* MemoryAllocator::AddFsaPage(FsaPool& pool) {
    auto* page = ::new (AllocatePages(kFsaPageBytes)) FsaPage{};
    const std::size_t available = kFsaPageBytes - sizeof(FsaPage) - (kAlignment - 1);
    page->block_count = available / (pool.block_size + sizeof(std::uint16_t));
    page->requested = reinterpret_cast<std::uint16_t*>(page + 1);
    const std::size_t offset = Align(sizeof(FsaPage) +
        page->block_count * sizeof(std::uint16_t));
    page->blocks = reinterpret_cast<std::byte*>(page) + offset;
    for (std::size_t i = page->block_count; i > 0; --i) {
        ::new (static_cast<void*>(page->requested + i - 1)) std::uint16_t(0);
        auto* node = ::new (static_cast<void*>(page->blocks + (i - 1) * pool.block_size))
            FreeNode{page->free_head};
        page->free_head = node;
    }
    page->next = pool.pages;
    pool.pages = page;
    return page;
}

void* MemoryAllocator::AllocateFsa(FsaPool& pool, std::size_t size) {
    FsaPage* page = pool.pages;
    while (page != nullptr && page->free_head == nullptr) {
        page = page->next;
    }
    if (page == nullptr) {
        page = AddFsaPage(pool);
    }
    FreeNode* node = page->free_head;
    page->free_head = node->next;
    const auto index = (reinterpret_cast<std::byte*>(node) - page->blocks) / pool.block_size;
    page->requested[index] = static_cast<std::uint16_t>(size);
    ++page->used_count;
    return node;
}

bool MemoryAllocator::FreeFsa(void* pointer) {
    for (auto& pool : pools_) {
        for (auto* page = pool.pages; page != nullptr; page = page->next) {
            if (!Contains(page, kFsaPageBytes, pointer)) {
                continue;
            }
            const auto start = reinterpret_cast<std::uintptr_t>(page->blocks);
            const auto address = reinterpret_cast<std::uintptr_t>(pointer);
            const bool aligned = address >= start &&
                (address - start) % pool.block_size == 0;
            const auto index = aligned ? (address - start) / pool.block_size : page->block_count;
            const bool valid = index < page->block_count && page->requested[index] != 0;
            assert(valid && "Pointer must be the start of an allocated FSA block");
            if (valid) {
                page->requested[index] = 0;
                --page->used_count;
                auto* node = ::new (pointer) FreeNode{page->free_head};
                page->free_head = node;
            }
            return true;
        }
    }
    return false;
}

void MemoryAllocator::AddFreeBlock(Block* block) noexcept {
    block->free_previous = nullptr;
    block->free_next = free_blocks_;
    if (free_blocks_ != nullptr) {
        free_blocks_->free_previous = block;
    }
    free_blocks_ = block;
}

void MemoryAllocator::RemoveFreeBlock(Block* block) noexcept {
    if (block->free_previous != nullptr) {
        block->free_previous->free_next = block->free_next;
    } else {
        free_blocks_ = block->free_next;
    }
    if (block->free_next != nullptr) {
        block->free_next->free_previous = block->free_previous;
    }
    block->free_previous = nullptr;
    block->free_next = nullptr;
}

void MemoryAllocator::AddCoalescePage() {
    auto* page = ::new (AllocatePages(kCoalescePageBytes)) CoalescePage{};
    auto* header = reinterpret_cast<std::byte*>(page) + Align(sizeof(CoalescePage));
    page->first = ::new (static_cast<void*>(header)) Block{};
    page->first->size = kCoalescePageBytes - Align(sizeof(CoalescePage)) - sizeof(Block);
    page->next = coalesce_pages_;
    coalesce_pages_ = page;
    AddFreeBlock(page->first);
}

void* MemoryAllocator::AllocateCoalesce(std::size_t size) {
    const std::size_t aligned = Align(size);  // Here size is at most 10 MiB.
    Block* block = free_blocks_;
    while (block != nullptr && block->size < aligned) {
        block = block->free_next;
    }
    if (block == nullptr) {
        AddCoalescePage();
        block = free_blocks_;
    }
    RemoveFreeBlock(block);
    if (block->size >= aligned + sizeof(Block) + kAlignment) {
        auto* location = reinterpret_cast<std::byte*>(block + 1) + aligned;
        auto* remainder = ::new (static_cast<void*>(location)) Block{};
        remainder->size = block->size - aligned - sizeof(Block);
        remainder->previous = block;
        remainder->next = block->next;
        if (remainder->next != nullptr) {
            remainder->next->previous = remainder;
        }
        block->size = aligned;
        block->next = remainder;
        AddFreeBlock(remainder);
    }
    block->used = true;
    block->requested = size;
    return block + 1;
}

bool MemoryAllocator::FreeCoalesce(void* pointer) {
    for (auto* page = coalesce_pages_; page != nullptr; page = page->next) {
        if (!Contains(page, kCoalescePageBytes, pointer)) {
            continue;
        }
        Block* block = page->first;
        while (block != nullptr && block + 1 != pointer) {
            block = block->next;
        }
        const bool valid = block != nullptr && block->used;
        assert(valid && "Pointer must be the start of an allocated Coalesce block");
        if (!valid) {
            return true;
        }
        block->used = false;
        block->requested = 0;
        if (block->previous != nullptr && !block->previous->used) {
            Block* previous = block->previous;
            RemoveFreeBlock(previous);
            previous->size += sizeof(Block) + block->size;
            previous->next = block->next;
            if (block->next != nullptr) {
                block->next->previous = previous;
            }
            block->~Block();
            block = previous;
        }
        if (block->next != nullptr && !block->next->used) {
            Block* next = block->next;
            RemoveFreeBlock(next);
            block->size += sizeof(Block) + next->size;
            block->next = next->next;
            if (block->next != nullptr) {
                block->next->previous = block;
            }
            next->~Block();
        }
        AddFreeBlock(block);
        return true;
    }
    return false;
}

void* MemoryAllocator::AllocateLarge(std::size_t size) {
    if (size > std::numeric_limits<std::size_t>::max() - sizeof(LargeBlock)) {
        throw std::bad_alloc();
    }
    const std::size_t bytes = RoundToOsPage(size + sizeof(LargeBlock));
    auto* block = ::new (AllocatePages(bytes)) LargeBlock{large_blocks_, bytes, size};
    large_blocks_ = block;
    return block + 1;
}

bool MemoryAllocator::FreeLarge(void* pointer) {
    LargeBlock** link = &large_blocks_;
    while (*link != nullptr) {
        LargeBlock* block = *link;
        if (Contains(block, block->bytes, pointer)) {
            const bool valid = block + 1 == pointer;
            assert(valid && "Pointer must be the start of an allocated OS block");
            if (valid) {
                *link = block->next;
                ReleasePages(block);
            }
            return true;
        }
        link = &block->next;
    }
    return false;
}

bool MemoryAllocator::HasLiveBlocks() const noexcept {
    for (const auto& pool : pools_) {
        for (auto* page = pool.pages; page != nullptr; page = page->next) {
            if (page->used_count != 0) {
                return true;
            }
        }
    }
    for (auto* page = coalesce_pages_; page != nullptr; page = page->next) {
        for (auto* block = page->first; block != nullptr; block = block->next) {
            if (block->used) {
                return true;
            }
        }
    }
    return large_blocks_ != nullptr;
}

void MemoryAllocator::ReleaseAll() noexcept {
    for (auto& pool : pools_) {
        while (pool.pages != nullptr) {
            FsaPage* page = pool.pages;
            pool.pages = page->next;
            ReleasePages(page);
        }
    }
    while (coalesce_pages_ != nullptr) {
        CoalescePage* page = coalesce_pages_;
        coalesce_pages_ = page->next;
        ReleasePages(page);
    }
    free_blocks_ = nullptr;
    while (large_blocks_ != nullptr) {
        LargeBlock* block = large_blocks_;
        large_blocks_ = block->next;
        ReleasePages(block);
    }
}

#ifndef NDEBUG
void MemoryAllocator::dumpStat() const {
    assert(initialized_ && "Call init() before dumpStat()");
    std::size_t total_used = 0;
    std::size_t total_free = 0;
    std::size_t regions = 0;
    std::cout << "MemoryAllocator statistics\n";
    for (const auto& pool : pools_) {
        std::size_t used = 0;
        std::size_t available = 0;
        for (auto* page = pool.pages; page != nullptr; page = page->next) {
            used += page->used_count;
            available += page->block_count - page->used_count;
            ++regions;
            std::cout << "  OS FSA page " << page << " bytes=" << kFsaPageBytes << '\n';
        }
        std::cout << "FSA " << pool.block_size << ": used=" << used
            << " free=" << available << '\n';
        total_used += used;
        total_free += available;
    }
    std::size_t used = 0;
    std::size_t available = 0;
    for (auto* page = coalesce_pages_; page != nullptr; page = page->next) {
        ++regions;
        std::cout << "  OS Coalesce page " << page << " bytes=" << kCoalescePageBytes << '\n';
        for (auto* block = page->first; block != nullptr; block = block->next) {
            if (block->used) {
                ++used;
            } else {
                ++available;
            }
        }
    }
    std::cout << "Coalesce: used=" << used << " free=" << available << '\n';
    total_used += used;
    total_free += available;
    used = 0;
    for (auto* block = large_blocks_; block != nullptr; block = block->next) {
        ++used;
        ++regions;
        std::cout << "  OS direct region " << block << " bytes=" << block->bytes << '\n';
    }
    std::cout << "Direct OS: used=" << used << " free=0\n";
    std::cout << "Total: used=" << total_used + used << " free=" << total_free
        << " OS regions=" << regions << '\n';
}

void MemoryAllocator::dumpBlocks() const {
    assert(initialized_ && "Call init() before dumpBlocks()");
    std::cout << "Allocated blocks\n";
    for (const auto& pool : pools_) {
        for (auto* page = pool.pages; page != nullptr; page = page->next) {
            for (std::size_t i = 0; i < page->block_count; ++i) {
                if (page->requested[i] != 0) {
                    std::cout << "FSA " << static_cast<void*>(page->blocks + i * pool.block_size)
                        << " requested=" << page->requested[i]
                        << " capacity=" << pool.block_size << '\n';
                }
            }
        }
    }
    for (auto* page = coalesce_pages_; page != nullptr; page = page->next) {
        for (auto* block = page->first; block != nullptr; block = block->next) {
            if (block->used) {
                std::cout << "Coalesce " << static_cast<void*>(block + 1)
                    << " requested=" << block->requested << " capacity=" << block->size << '\n';
            }
        }
    }
    for (auto* block = large_blocks_; block != nullptr; block = block->next) {
        std::cout << "OS " << static_cast<void*>(block + 1)
            << " requested=" << block->requested << '\n';
    }
}
#endif
