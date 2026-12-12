#pragma once

#include <utility>

#include "common/types.hpp"
#include "storage/page.hpp"

namespace db {

// Forward declaration avoids a circular #include with buffer_pool_manager.hpp
class BufferPoolManager;

class PageGuard {
public:
    PageGuard() = default;
    PageGuard(BufferPoolManager* bpm, Page* page) : bpm_(bpm), page_(page) {}

    // Automatically unpins the page when the guard goes out of scope
    ~PageGuard();

    // Prevent copying (two guards must never share ownership of the same pin)
    PageGuard(const PageGuard&) = delete;
    PageGuard& operator=(const PageGuard&) = delete;

    // Allow transferring ownership via std::move
    PageGuard(PageGuard&& other) noexcept;
    PageGuard& operator=(PageGuard&& other) noexcept;

    // Manually release the pin early before scope exit
    void drop();

    // Read-only access (leaves is_dirty_ untouched)
    const char* get_data() const { return page_->get_data(); }

    // Mutable access (automatically marks the page dirty)
    char* get_data_mut() {
        is_dirty_ = true;
        return page_->get_data();
    }

    // Typed overlay helpers (e.g., guard.as_mut<SlottedPage>())
    template <typename T>
    const T* as() const {
        return reinterpret_cast<const T*>(get_data());
    }

    template <typename T>
    T* as_mut() {
        return reinterpret_cast<T*>(get_data_mut());
    }

    page_id_t get_page_id() const {
        return page_ != nullptr ? page_->get_page_id() : INVALID_PAGE_ID;
    }

    bool is_dirty() const { return is_dirty_; }
    bool is_valid() const { return page_ != nullptr; }
    explicit operator bool() const { return page_ != nullptr; }

private:
    BufferPoolManager* bpm_{nullptr};
    Page* page_{nullptr};
    bool is_dirty_{false};
};

}  // namespace db