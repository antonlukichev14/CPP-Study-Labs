#ifndef LAB04_MEMORY_ALLOCATOR_H_
#define LAB04_MEMORY_ALLOCATOR_H_

#include <cstddef>

class MemoryAllocator {
public:
    MemoryAllocator() = default;
    virtual ~MemoryAllocator();

    MemoryAllocator(const MemoryAllocator&) = delete;
    MemoryAllocator& operator=(const MemoryAllocator&) = delete;
    MemoryAllocator(MemoryAllocator&&) = delete;
    MemoryAllocator& operator=(MemoryAllocator&&) = delete;

    virtual void init();
    virtual void destroy();
    virtual void* alloc(std::size_t size);
    virtual void free(void* pointer);

#ifndef NDEBUG
    virtual void dumpStat() const;
    virtual void dumpBlocks() const;
#endif

private:
    struct FreeNode;
    struct FsaPage;
    struct Block;
    struct CoalescePage;
    struct LargeBlock;

    struct FsaPool {
        std::size_t block_size = 0;
        FsaPage* pages = nullptr;
    };

    FsaPage* AddFsaPage(FsaPool& pool);
    void* AllocateFsa(FsaPool& pool, std::size_t size);
    bool FreeFsa(void* pointer);

    void AddCoalescePage();
    void* AllocateCoalesce(std::size_t size);
    bool FreeCoalesce(void* pointer);
    void AddFreeBlock(Block* block) noexcept;
    void RemoveFreeBlock(Block* block) noexcept;

    void* AllocateLarge(std::size_t size);
    bool FreeLarge(void* pointer);
    bool HasLiveBlocks() const noexcept;
    void ReleaseAll() noexcept;

    FsaPool pools_[6]{};
    CoalescePage* coalesce_pages_ = nullptr;
    Block* free_blocks_ = nullptr;
    LargeBlock* large_blocks_ = nullptr;
    bool initialized_ = false;
};

#endif  // LAB04_MEMORY_ALLOCATOR_H_
