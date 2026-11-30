#pragma once

#include "BoundedVector.h"
#include "Result.h"

#include <algorithm>
#include <cstddef>
#include <span>

/// A fixed-capacity pool for managing objects of type T.
template<typename T>
class Pool
{
public:
    Pool() = delete;
    explicit Pool(const size_t capacity)
        : m_Heap(capacity),
          m_FreeList(capacity),
          m_LiveList(capacity)
    {
        for(size_t i = 0; i < capacity; ++i)
        {
            Storage& storage = m_Heap.emplace_back();
            m_FreeList.push_back(&storage);
        }
    }
    ~Pool() { Destroy(); }
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;
    Pool(Pool&&) = default;
    Pool& operator=(Pool&& other) noexcept
    {
        if(this != &other)
        {
            Destroy();
            m_Heap = std::move(other.m_Heap);
            m_FreeList = std::move(other.m_FreeList);
            m_LiveList = std::move(other.m_LiveList);
        }
        return *this;
    }

    /// Constructs an object of type T by calling its constructor with the provided arguments.
    /// Returns a pointer to the constructed object, or nullptr if the pool is exhausted.
    template<typename... Args>
    T* Construct(Args&&... args)
    {
        GG_ASSERT(!m_FreeList.empty(), "Pool is out of memory");

        if(m_FreeList.empty())
        {
            return nullptr;
        }

        void* storagePtr = static_cast<void*>(m_FreeList.back());
        m_FreeList.pop_back();
        T* ptr = std::construct_at(static_cast<T*>(storagePtr), std::forward<Args>(args)...);
        m_LiveList.push_back(ptr);
        return ptr;
    }

    /// Creates an object of type T using its static Create method and stores it in the pool.
    /// Returns a Result containing a pointer to the created object, or an error if creation fails.
    template<typename... Args>
    Result<T*> Create(Args&&... args)
    {
        // Make sure T has a static Create method returning Result<T>
        static_assert(
            requires(Args&&... a) {
                { T::Create(std::forward<Args>(a)...) } -> std::same_as<Result<T>>;
            },
            "T must have a static Create method returning Result<T>");

        // Make sure T is move constructible
        static_assert(std::is_move_constructible_v<T>, "T must be move constructible");

        GG_CHECKB(!m_FreeList.empty(), "Pool is exhausted");

        auto result = T::Create(std::forward<Args>(args)...);
        GG_CHECKB(result, "Failed to create object");

        void* storagePtr = static_cast<void*>(m_FreeList.back());
        m_FreeList.pop_back();
        T* ptr = std::construct_at(static_cast<T*>(storagePtr), std::move(*result));
        m_LiveList.push_back(ptr);
        return ptr;
    }

    void Deallocate(T* ptr)
    {
        GG_ASSERT(ptr != nullptr, "Attempting to deallocate a null pointer");
        GG_ASSERT(!m_LiveList.empty(), "Live list is empty");
        GG_ASSERT(m_FreeList.size() < m_FreeList.capacity(), "Free list is full");

        auto it = std::find(m_LiveList.begin(), m_LiveList.end(), ptr);

        if(GG_VERIFYB(it != m_LiveList.end(), "Pointer not found in live list"))
        {
            ptr->~T();
            void* storagePtr = static_cast<void*>(ptr);
            m_FreeList.push_back(static_cast<Storage*>(storagePtr));

            *it = m_LiveList.back();
            m_LiveList.pop_back();
        }
    }

    std::span<T* const> GetLiveList() { return m_LiveList; }
    std::span<const T* const> GetLiveList() const { return m_LiveList; }

    size_t size() const { return m_LiveList.size(); }

    size_t capacity() const { return m_Heap.capacity(); }

private:
    void Destroy()
    {
        while(!m_LiveList.empty())
        {
            T* ptr = m_LiveList.back();
            Deallocate(ptr);
        }
    }

    struct Storage
    {
        alignas(T) std::uint8_t data[sizeof(T)];
    };

    BoundedVector<Storage> m_Heap;

    BoundedVector<Storage*> m_FreeList;

    BoundedVector<T*> m_LiveList;
};