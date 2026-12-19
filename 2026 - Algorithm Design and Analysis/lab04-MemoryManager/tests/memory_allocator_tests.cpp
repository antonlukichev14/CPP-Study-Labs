#include "memory_allocator.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef NDEBUG
#include <crtdbg.h>
#endif

namespace {

constexpr std::size_t kTenMiB = 10 * 1024 * 1024;

static_assert(!std::is_copy_constructible_v<MemoryAllocator>);
static_assert(!std::is_move_constructible_v<MemoryAllocator>);
static_assert(std::has_virtual_destructor_v<MemoryAllocator>);

MEMORY_BASIC_INFORMATION Region(const void* pointer) {
    MEMORY_BASIC_INFORMATION info{};
    EXPECT_EQ(VirtualQuery(pointer, &info, sizeof(info)), sizeof(info));
    return info;
}

class AllocatorTest : public testing::Test {
protected:
    void SetUp() override { allocator.init(); }
    void TearDown() override { allocator.destroy(); }
    MemoryAllocator allocator;
};

void CheckBytes(const void* pointer, std::size_t size, unsigned char pattern) {
    const auto* bytes = static_cast<const unsigned char*>(pointer);
    for (std::size_t i = 0; i < size; ++i) {
        ASSERT_EQ(bytes[i], pattern) << "byte " << i << " of " << size;
    }
}

TEST(AllocatorLifecycleTest, UninitializedObjectOwnsNoMemory) {
    MemoryAllocator allocator;
}

TEST_F(AllocatorTest, SupportsExampleObjectsAndNullFree) {
    auto* integer = ::new (allocator.alloc(sizeof(int))) int(42);
    auto* real = ::new (allocator.alloc(sizeof(double))) double(3.5);
    auto* values = static_cast<int*>(allocator.alloc(10 * sizeof(int)));
    for (int i = 0; i < 10; ++i) {
        ::new (static_cast<void*>(values + i)) int(i * 3);
    }
    EXPECT_EQ(*integer, 42);
    EXPECT_EQ(*real, 3.5);
    EXPECT_EQ(values[9], 27);
    allocator.free(nullptr);
    allocator.free(values);
    allocator.free(real);
    allocator.free(integer);
}

TEST_F(AllocatorTest, AlignsBoundarySizesAndKeepsAllocationsIndependent) {
    const std::size_t sizes[] = {0, 1, 8, 15, 16, 17, 31, 32, 33, 63, 64,
        65, 127, 128, 129, 255, 256, 257, 511, 512, 513, 514, 1023, 4097};
    std::vector<void*> pointers;
    for (std::size_t i = 0; i < std::size(sizes); ++i) {
        void* pointer = allocator.alloc(sizes[i]);
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(pointer) % 8, 0u);
        const auto bytes = std::max<std::size_t>(1, sizes[i]);
        std::memset(pointer, static_cast<int>(i + 1), bytes);
        pointers.push_back(pointer);
    }
    for (std::size_t i = 0; i < pointers.size(); ++i) {
        CheckBytes(pointers[i], std::max<std::size_t>(1, sizes[i]),
            static_cast<unsigned char>(i + 1));
        allocator.free(pointers[i]);
    }
}

TEST_F(AllocatorTest, RoutesRequestsToSixSeparateFsaClasses) {
    const std::size_t classes[] = {16, 32, 64, 128, 256, 512};
    std::array<void*, 6> bases{};
    std::size_t previous = 0;
    for (std::size_t i = 0; i < std::size(classes); ++i) {
        void* first = allocator.alloc(previous + 1);
        void* second = allocator.alloc(classes[i]);
        bases[i] = Region(first).AllocationBase;
        EXPECT_EQ(bases[i], Region(second).AllocationBase);
        EXPECT_EQ(static_cast<std::byte*>(second) - static_cast<std::byte*>(first), classes[i]);
        for (std::size_t j = 0; j < i; ++j) {
            EXPECT_NE(bases[i], bases[j]);
        }
        allocator.free(second);
        allocator.free(first);
        previous = classes[i];
    }
}

TEST_F(AllocatorTest, ReusesFsaBlocksWithoutDisturbingLiveNeighbors) {
    void* a = allocator.alloc(17);
    void* b = allocator.alloc(32);
    std::memset(b, 0x7b, 32);
    allocator.free(a);
    void* reused = allocator.alloc(31);
    EXPECT_EQ(reused, a);
    CheckBytes(b, 32, 0x7b);
    allocator.free(b);
    allocator.free(reused);
}

TEST_F(AllocatorTest, EveryFsaClassCanGrowBeyondOneOsPage) {
    for (std::size_t size : {16u, 32u, 64u, 128u, 256u, 512u}) {
        const std::size_t count = 65536 / size + 32;
        std::vector<void*> pointers;
        pointers.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            void* pointer = allocator.alloc(size);
            std::memset(pointer, static_cast<int>(i % 251), size);
            pointers.push_back(pointer);
        }
        EXPECT_NE(Region(pointers.front()).AllocationBase, Region(pointers.back()).AllocationBase);
        for (std::size_t i = 0; i < count; ++i) {
            CheckBytes(pointers[i], size, static_cast<unsigned char>(i % 251));
        }
        std::mt19937 generator(42);
        std::shuffle(pointers.begin(), pointers.end(), generator);
        for (void* pointer : pointers) {
            allocator.free(pointer);
        }
    }
}

TEST_F(AllocatorTest, Routes512513TenMiBAndLargerCorrectly) {
    void* small = allocator.alloc(512);
    void* medium = allocator.alloc(513);
    void* boundary = allocator.alloc(kTenMiB);
    void* large = allocator.alloc(kTenMiB + 1);
    EXPECT_NE(Region(small).AllocationBase, Region(medium).AllocationBase);
    EXPECT_EQ(Region(medium).AllocationBase, Region(boundary).AllocationBase);
    EXPECT_NE(Region(large).AllocationBase, Region(boundary).AllocationBase);
    for (void* pointer : {small, medium, boundary, large}) {
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(pointer) % 8, 0u);
        EXPECT_EQ(Region(pointer).Protect, static_cast<DWORD>(PAGE_READWRITE));
        allocator.free(pointer);
    }
}

TEST_F(AllocatorTest, SplitsFreedCoalesceBlockAndKeepsNeighborsIntact) {
    void* first = allocator.alloc(1024);
    void* middle = allocator.alloc(1024);
    void* last = allocator.alloc(1024);
    std::memset(last, 0x55, 1024);
    allocator.free(middle);
    void* reused = allocator.alloc(600);
    EXPECT_EQ(reused, middle);
    CheckBytes(last, 1024, 0x55);
    allocator.free(first);
    allocator.free(last);
    allocator.free(reused);
}

TEST_F(AllocatorTest, CoalescesWithFreeNeighborOnEitherSide) {
    for (bool free_left_first : {true, false}) {
        void* a = allocator.alloc(4096);
        void* b = allocator.alloc(4096);
        void* barrier = allocator.alloc(4096);
        std::memset(barrier, 0x61, 4096);
        allocator.free(free_left_first ? a : b);
        allocator.free(free_left_first ? b : a);
        void* combined = allocator.alloc(7000);
        EXPECT_EQ(combined, a);
        CheckBytes(barrier, 4096, 0x61);
        allocator.free(combined);
        allocator.free(barrier);
    }
}

TEST_F(AllocatorTest, CoalescesBothNeighborsInOneFree) {
    void* a = allocator.alloc(4096);
    void* b = allocator.alloc(4096);
    void* c = allocator.alloc(4096);
    void* barrier = allocator.alloc(4096);
    std::memset(barrier, 0x39, 4096);
    allocator.free(a);
    allocator.free(c);
    allocator.free(b);
    void* combined = allocator.alloc(11000);
    EXPECT_EQ(combined, a);
    CheckBytes(barrier, 4096, 0x39);
    allocator.free(barrier);
    allocator.free(combined);
}

TEST_F(AllocatorTest, GrowsCoalesceAndReusesWholePages) {
    void* a = allocator.alloc(kTenMiB);
    void* b = allocator.alloc(kTenMiB);
    const auto a_base = Region(a).AllocationBase;
    const auto b_base = Region(b).AllocationBase;
    EXPECT_NE(a_base, b_base);
    static_cast<unsigned char*>(a)[kTenMiB - 1] = 0x72;
    static_cast<unsigned char*>(b)[kTenMiB - 1] = 0x27;
    EXPECT_EQ(static_cast<unsigned char*>(a)[kTenMiB - 1], 0x72);
    allocator.free(a);
    allocator.free(b);
    void* reused = allocator.alloc(kTenMiB);
    const auto base = Region(reused).AllocationBase;
    EXPECT_TRUE(base == a_base || base == b_base);
    allocator.free(reused);
}

TEST_F(AllocatorTest, LargeRegionsAreIndependentAndReleasedImmediately) {
    constexpr std::size_t size = kTenMiB + 123;
    void* a = allocator.alloc(size);
    void* b = allocator.alloc(size);
    const auto a_base = Region(a).AllocationBase;
    EXPECT_NE(a_base, Region(b).AllocationBase);
    auto* bytes = static_cast<unsigned char*>(b);
    bytes[0] = 0x12;
    bytes[size - 1] = 0x34;
    allocator.free(a);
    EXPECT_EQ(Region(a_base).State, static_cast<DWORD>(MEM_FREE));
    EXPECT_EQ(bytes[0], 0x12);
    EXPECT_EQ(bytes[size - 1], 0x34);
    allocator.free(b);
}

TEST_F(AllocatorTest, ImpossibleSizeThrowsWithoutDamagingExistingAllocations) {
    void* existing = allocator.alloc(1000);
    std::memset(existing, 0x18, 1000);
    EXPECT_THROW(allocator.alloc(std::numeric_limits<std::size_t>::max()), std::bad_alloc);
    EXPECT_THROW(allocator.alloc(std::numeric_limits<std::size_t>::max() - 128), std::bad_alloc);
    CheckBytes(existing, 1000, 0x18);
    allocator.free(existing);
}

TEST_F(AllocatorTest, RandomAllocationTracePreservesEveryLivePayload) {
    struct Allocation {
        void* pointer;
        std::size_t size;
        unsigned char pattern;
    };
    const std::size_t sizes[] = {1, 16, 17, 32, 33, 64, 128, 256, 512,
        513, 777, 1024, 4096, 8193, 32768};
    std::mt19937 generator(20261219);
    std::vector<Allocation> live;
    for (int step = 0; step < 3000; ++step) {
        if (live.empty() || (live.size() < 64 && generator() % 3 != 0)) {
            const auto size = sizes[generator() % std::size(sizes)];
            const auto pattern = static_cast<unsigned char>(step % 251);
            void* pointer = allocator.alloc(size);
            std::memset(pointer, pattern, size);
            live.push_back({pointer, size, pattern});
        } else {
            const auto index = generator() % live.size();
            const auto item = live[index];
            CheckBytes(item.pointer, item.size, item.pattern);
            allocator.free(item.pointer);
            live[index] = live.back();
            live.pop_back();
        }
    }
    for (const auto& item : live) {
        CheckBytes(item.pointer, item.size, item.pattern);
        allocator.free(item.pointer);
    }
}

TEST(AllocatorLifecycleTest, DestroyReleasesAllPoolsAndAllowsReinitialization) {
    MemoryAllocator allocator;
    allocator.init();
    std::vector<void*> bases;
    for (std::size_t size : {16u, 32u, 64u, 128u, 256u, 512u, 513u, 10485761u}) {
        void* pointer = allocator.alloc(size);
        bases.push_back(Region(pointer).AllocationBase);
        allocator.free(pointer);
    }
    allocator.destroy();
    for (void* base : bases) {
        EXPECT_EQ(Region(base).State, static_cast<DWORD>(MEM_FREE));
    }
    allocator.init();
    void* pointer = allocator.alloc(1024);
    std::memset(pointer, 0x62, 1024);
    CheckBytes(pointer, 1024, 0x62);
    allocator.free(pointer);
    allocator.destroy();
}

TEST(AllocatorLifecycleTest, VirtualInterfaceWorksThroughBasePointer) {
    struct Derived : MemoryAllocator {
        explicit Derived(bool& flag) : flag(flag) {}
        ~Derived() override { flag = true; }
        bool& flag;
    };
    bool destroyed = false;
    MemoryAllocator* allocator = new Derived(destroyed);
    allocator->init();
    void* pointer = allocator->alloc(16);
    allocator->free(pointer);
    allocator->destroy();
    delete allocator;
    EXPECT_TRUE(destroyed);
}

#ifndef NDEBUG
TEST_F(AllocatorTest, DiagnosticsReportLiveBlocksAndOsRegions) {
    void* small = allocator.alloc(13);
    void* medium = allocator.alloc(1000);
    void* large = allocator.alloc(kTenMiB + 1);
    testing::internal::CaptureStdout();
    allocator.dumpStat();
    const std::string stats = testing::internal::GetCapturedStdout();
    EXPECT_NE(stats.find("FSA 16: used=1"), std::string::npos);
    EXPECT_NE(stats.find("Coalesce: used=1"), std::string::npos);
    EXPECT_NE(stats.find("Direct OS: used=1"), std::string::npos);
    EXPECT_NE(stats.find("Total: used=3"), std::string::npos);
    EXPECT_NE(stats.find("OS regions=8"), std::string::npos);
    EXPECT_NE(stats.find("bytes=65536"), std::string::npos);
    testing::internal::CaptureStdout();
    allocator.dumpBlocks();
    const std::string blocks = testing::internal::GetCapturedStdout();
    EXPECT_NE(blocks.find("requested=13 capacity=16"), std::string::npos);
    EXPECT_NE(blocks.find("requested=1000"), std::string::npos);
    EXPECT_NE(blocks.find("requested=10485761"), std::string::npos);
    allocator.free(small);
    allocator.free(medium);
    allocator.free(large);
    testing::internal::CaptureStdout();
    allocator.dumpStat();
    const std::string empty = testing::internal::GetCapturedStdout();
    EXPECT_NE(empty.find("Coalesce: used=0 free=1"), std::string::npos);
    EXPECT_NE(empty.find("Total: used=0"), std::string::npos);
}

TEST(AllocatorDeathTest, AllocBeforeInitIsRejected) {
    EXPECT_DEATH({ MemoryAllocator a; a.alloc(16); }, "Call init");
}

TEST(AllocatorDeathTest, FreeBeforeInitIsRejected) {
    EXPECT_DEATH({ MemoryAllocator a; a.free(nullptr); }, "Call init");
}

TEST(AllocatorDeathTest, DoubleInitIsRejected) {
    EXPECT_DEATH({ MemoryAllocator a; a.init(); a.init(); }, "already initialized");
}

TEST(AllocatorDeathTest, DestroyBeforeInitIsRejected) {
    EXPECT_DEATH({ MemoryAllocator a; a.destroy(); }, "Call init");
}

TEST(AllocatorDeathTest, AllocAfterDestroyIsRejected) {
    EXPECT_DEATH({ MemoryAllocator a; a.init(); a.destroy(); a.alloc(16); }, "Call init");
}

TEST(AllocatorDeathTest, DestructorRequiresExplicitDestroy) {
    EXPECT_DEATH({ MemoryAllocator a; a.init(); }, "Call destroy");
}

TEST(AllocatorDeathTest, DestroyDetectsLeaksInEveryAllocationStrategy) {
    for (std::size_t size : {16u, 513u, 10485761u}) {
        EXPECT_DEATH({ MemoryAllocator a; a.init(); a.alloc(size); a.destroy(); }, "live blocks");
    }
}

TEST(AllocatorDeathTest, ForeignPointersAreRejected) {
    EXPECT_DEATH({ MemoryAllocator a; a.init(); int foreign = 0; a.free(&foreign); },
        "Pointer does not belong");
}

TEST(AllocatorDeathTest, OtherAllocatorsPointersAreRejected) {
    EXPECT_DEATH({
        MemoryAllocator a; MemoryAllocator b; a.init(); b.init();
        void* pointer = b.alloc(16); a.free(pointer);
    }, "Pointer does not belong");
}

TEST(AllocatorDeathTest, InteriorPointersAreRejectedInEveryAllocationStrategy) {
    for (std::size_t size : {16u, 513u, 10485761u}) {
        EXPECT_DEATH({
            MemoryAllocator a; a.init();
            auto* pointer = static_cast<std::byte*>(a.alloc(size));
            a.free(pointer + 8);
        }, "Pointer must be the start");
    }
}

TEST(AllocatorDeathTest, DoubleFreeIsRejectedInEveryAllocationStrategy) {
    for (std::size_t size : {16u, 513u, 10485761u}) {
        EXPECT_DEATH({
            MemoryAllocator a; a.init(); void* pointer = a.alloc(size);
            a.free(pointer); a.free(pointer);
        }, "Pointer");
    }
}

TEST(AllocatorDeathTest, DiagnosticsRequireInitialization) {
    EXPECT_DEATH({ MemoryAllocator a; a.dumpStat(); }, "Call init");
    EXPECT_DEATH({ MemoryAllocator a; a.dumpBlocks(); }, "Call init");
}
#else
TEST(AllocatorLifecycleTest, ReleaseDestructorFreesRegionsEvenWithoutDestroy) {
    std::array<void*, 3> bases{};
    {
        MemoryAllocator allocator;
        allocator.init();
        const std::size_t sizes[] = {16, 513, kTenMiB + 1};
        for (std::size_t i = 0; i < bases.size(); ++i) {
            bases[i] = Region(allocator.alloc(sizes[i])).AllocationBase;
        }
    }
    for (void* base : bases) {
        EXPECT_EQ(Region(base).State, static_cast<DWORD>(MEM_FREE));
    }
}

TEST(AllocatorLifecycleTest, ReleaseDestroyAlsoReleasesOutstandingBlocks) {
    MemoryAllocator allocator;
    allocator.init();
    const auto base = Region(allocator.alloc(kTenMiB + 1)).AllocationBase;
    allocator.destroy();
    EXPECT_EQ(Region(base).State, static_cast<DWORD>(MEM_FREE));
}
#endif

}  // namespace

int main(int argc, char** argv) {
    // Assertions in child processes must print to stderr, not open a dialog.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#ifndef NDEBUG
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
