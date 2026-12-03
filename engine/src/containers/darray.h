#pragma once

#include "core/assert.h"
#include "core/mgmemory.h"

template <typename T> class darray {
  static_assert(__is_trivially_copyable(T),
                "darray requires a trivially copyable element type");

public:
  darray() = default;
  darray(const darray &) = delete;
  darray &operator=(const darray &) = delete;

  ~darray() {
    if (elements_)
      mg_free(elements_, capacity_ * sizeof(T), MEMORY_TAG_DARRAY);
  }

  u64 size() const noexcept { return length_; }
  u64 capacity() const noexcept { return capacity_; }
  T *data() noexcept { return elements_; }
  const T *data() const noexcept { return elements_; }

  T &operator[](u64 index) noexcept { return elements_[index]; }
  const T &operator[](u64 index) const noexcept { return elements_[index]; }

  void reserve(u64 capacity) {
    if (capacity <= capacity_)
      return;

    MGO_ASSERT(capacity <= static_cast<u64>(-1) / sizeof(T));
    T *elements =
        static_cast<T *>(mg_allocate(capacity * sizeof(T), MEMORY_TAG_DARRAY));
    for (u64 i = 0; i < length_; ++i)
      new (&elements[i]) T(elements_[i]);

    if (elements_)
      mg_free(elements_, capacity_ * sizeof(T), MEMORY_TAG_DARRAY);

    elements_ = elements;
    capacity_ = capacity;
  }

  void push_back(T value) {
    if (length_ == capacity_) {
      MGO_ASSERT(capacity_ <= static_cast<u64>(-1) / 2);
      reserve(capacity_ == 0 ? 1 : capacity_ * 2);
    }

    new (&elements_[length_]) T(value);
    ++length_;
  }

  void insert(u64 index, T value) {
    MGO_ASSERT(index <= length_);
    push_back(value);
    for (u64 i = length_ - 1; i > index; --i)
      elements_[i] = elements_[i - 1];
    elements_[index] = value;
  }

  void pop_back() {
    if (length_ > 0) {
      --length_;
      elements_[length_].~T();
    }
  }

  void erase(u64 index) {
    MGO_ASSERT(index < length_);
    for (u64 i = index; i + 1 < length_; ++i)
      elements_[i] = elements_[i + 1];
    pop_back();
  }

private:
  T *elements_ = nullptr;
  u64 capacity_ = 0;
  u64 length_ = 0;
};
