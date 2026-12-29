#pragma once
// Counted references: command streams and descriptor pools keep what they name alive after the game has destroyed it.

#include <atomic>
#include <utility>

namespace pce {
namespace vk {

class RefCounted {
public:
    void AddRef() const { m_Count.fetch_add(1, std::memory_order_relaxed); }
    void Release() const {
        if (m_Count.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            delete this;
        }
    }

    bool IsShared() const { return m_Count.load(std::memory_order_acquire) > 1; }

protected:
    virtual ~RefCounted() {}

private:
    mutable std::atomic<int> m_Count{1};
};

template <class T>
class Ref {
public:
    Ref() {}
    /** Shares `object`. */
    explicit Ref(T* object) : m_Object(object) {
        if (object != nullptr) {
            object->AddRef();
        }
    }
    Ref(const Ref& other) : Ref(other.m_Object) {}
    Ref(Ref&& other) noexcept : m_Object(other.m_Object) { other.m_Object = nullptr; }
    ~Ref() {
        if (m_Object != nullptr) {
            m_Object->Release();
        }
    }
    Ref& operator=(Ref other) {
        std::swap(m_Object, other.m_Object);
        return *this;
    }
    T* get() const { return m_Object; }
    T* operator->() const { return m_Object; }
    explicit operator bool() const { return m_Object != nullptr; }

private:
    T* m_Object = nullptr;
};

}  // namespace vk
}  // namespace pce
