#include "memory_allocator.h"

#include <iostream>
#include <new>

int main() {
    MemoryAllocator allocator;
    allocator.init();
    auto* number = ::new (allocator.alloc(sizeof(int))) int(42);
    auto* fraction = ::new (allocator.alloc(sizeof(double))) double(3.5);
    int* array = static_cast<int*>(allocator.alloc(10 * sizeof(int)));
    for (int i = 0; i < 10; ++i) {
        ::new (static_cast<void*>(array + i)) int(i * 2);
    }
    void* medium = allocator.alloc(4096);
    void* large = allocator.alloc(10 * 1024 * 1024 + 1);
    std::cout << "int=" << *number << ", double=" << *fraction
        << ", array[9]=" << array[9] << '\n';
#ifndef NDEBUG
    allocator.dumpStat();
    allocator.dumpBlocks();
#endif
    allocator.free(large);
    allocator.free(medium);
    allocator.free(array);
    allocator.free(fraction);
    allocator.free(number);
#ifndef NDEBUG
    std::cout << "\nAfter free:\n";
    allocator.dumpStat();
#endif
    allocator.destroy();
}
