#ifndef LAB02_ARRAY_H_
#define LAB02_ARRAY_H_

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

template <typename T>
class Array final {
    // malloc guarantees alignment for types with fundamental alignment.
    static_assert(alignof(T) <= alignof(std::max_align_t),
        "Array does not support over-aligned types");

public:
    class Iterator final {
    public:
        const T& get() const { return array_[index_]; }
        void set(const T& value) { array_[index_] = value; }
        void next() {
            assert(hasNext());
            index_ += step_;
        }
        // As in the assignment's loop: true while get() is valid.
        bool hasNext() const { return index_ >= 0 && index_ < array_.size(); }

    private:
        friend class Array;
        Iterator(Array& array, int index, int step)
            : array_(array), index_(index), step_(step) {}

        Array& array_;
        int index_;
        int step_;
    };

    class ConstIterator final {
    public:
        const T& get() const { return array_[index_]; }
        void next() {
            assert(hasNext());
            index_ += step_;
        }
        bool hasNext() const { return index_ >= 0 && index_ < array_.size(); }

    private:
        friend class Array;
        ConstIterator(const Array& array, int index, int step)
            : array_(array), index_(index), step_(step) {}

        const Array& array_;
        int index_;
        int step_;
    };

    Array() : Array(kDefaultCapacity) {}

    explicit Array(int capacity) : data_(Allocate(capacity)), capacity_(capacity) {}

    Array(const Array& other) : Array(other.capacity_) {
        // If copying throws, the delegating constructor's destructor cleans up
        // the buffer and the size_ elements already constructed.
        for (; size_ < other.size_; ++size_) {
            ::new (static_cast<void*>(data_ + size_)) T(other.data_[size_]);
        }
    }

    Array(Array&& other) noexcept
        : data_(std::exchange(other.data_, nullptr)),
          size_(std::exchange(other.size_, 0)),
          capacity_(std::exchange(other.capacity_, 0)) {}

    ~Array() {
        Destroy(data_, size_);
        std::free(data_);
    }

    // The parameter copies an lvalue or takes the buffer from an rvalue.
    Array& operator=(Array other) noexcept {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
        std::swap(capacity_, other.capacity_);
        return *this;
    }

    int insert(const T& value) { return insert(size_, value); }

    int insert(int index, const T& value) {
        assert(index >= 0 && index <= size_);
        // value may refer to an element about to move or lose its buffer.
        T saved(value);
        EnsureCapacity();

        int hole = size_;
        try {
            for (; hole > index; --hole) {
                ::new (static_cast<void*>(data_ + hole))
                    T(std::move_if_noexcept(data_[hole - 1]));
                data_[hole - 1].~T();
            }
            ::new (static_cast<void*>(data_ + index)) T(std::move_if_noexcept(saved));
        } catch (...) {
            // Keep the live prefix if construction fails during the shift.
            Destroy(data_ + hole + 1, size_ - hole);
            size_ = hole;
            throw;
        }
        ++size_;
        return index;
    }

    void remove(int index) {
        assert(index >= 0 && index < size_);
        data_[index].~T();
        int hole = index;
        try {
            for (; hole < size_ - 1; ++hole) {
                ::new (static_cast<void*>(data_ + hole))
                    T(std::move_if_noexcept(data_[hole + 1]));
                data_[hole + 1].~T();
            }
        } catch (...) {
            Destroy(data_ + hole + 1, size_ - hole - 1);
            size_ = hole;
            throw;
        }
        --size_;
    }

    const T& operator[](int index) const {
        assert(index >= 0 && index < size_);
        return data_[index];
    }

    T& operator[](int index) {
        assert(index >= 0 && index < size_);
        return data_[index];
    }

    int size() const { return size_; }

    Iterator iterator() { return Iterator(*this, 0, 1); }
    ConstIterator iterator() const { return ConstIterator(*this, 0, 1); }
    Iterator reverseIterator() { return Iterator(*this, size_ - 1, -1); }
    ConstIterator reverseIterator() const {
        return ConstIterator(*this, size_ - 1, -1);
    }

private:
    static constexpr int kDefaultCapacity = 8;

    static T* Allocate(int capacity) {
        if (capacity < 0) {
            throw std::invalid_argument("Array capacity cannot be negative");
        }
        if (static_cast<std::size_t>(capacity) >
            std::numeric_limits<std::size_t>::max() / sizeof(T)) {
            throw std::length_error("Array capacity is too large");
        }
        if (capacity == 0) {
            return nullptr;
        }
        auto* data = static_cast<T*>(std::malloc(sizeof(T) * capacity));
        if (data == nullptr) {
            throw std::bad_alloc();
        }
        return data;
    }

    static void Destroy(T* data, int count) noexcept {
        for (int i = count; i > 0; --i) {
            data[i - 1].~T();
        }
    }

    void EnsureCapacity() {
        if (size_ < capacity_) {
            return;
        }
        if (capacity_ > std::numeric_limits<int>::max() / 2) {
            throw std::length_error("Array capacity cannot be doubled");
        }
        const int new_capacity = capacity_ == 0 ? 1 : capacity_ * 2;
        T* new_data = Allocate(new_capacity);
        int constructed = 0;
        try {
            for (; constructed < size_; ++constructed) {
                ::new (static_cast<void*>(new_data + constructed))
                    T(std::move_if_noexcept(data_[constructed]));
            }
        } catch (...) {
            Destroy(new_data, constructed);
            std::free(new_data);
            throw;
        }
        Destroy(data_, size_);
        std::free(data_);
        data_ = new_data;
        capacity_ = new_capacity;
    }

    T* data_ = nullptr;
    int size_ = 0;
    int capacity_ = 0;
};

#endif  // LAB02_ARRAY_H_
