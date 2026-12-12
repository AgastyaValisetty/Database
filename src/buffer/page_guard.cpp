#include "buffer/page_guard.hpp"

#include "buffer/buffer_pool_manager.hpp"

namespace db {
PageGuard::~PageGuard() {
    drop();
}

PageGuard::PageGuard(PageGuard&& other) noexcept
    : bpm_(other.bpm_), page_(other.page_), is_dirty_(other.is_dirty_) {
    other.bpm_ = nullptr;
    other.page_ = nullptr;
    other.is_dirty_ = false;
}

PageGuard& PageGuard::operator=(PageGuard&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    //Release anything that the guard owns
    drop();

    bpm_ = other.bpm_;
    page_ = other.page_;
    is_dirty_ = other.is_dirty_;

    other.bpm_ = nullptr;
    other.page_ = nullptr;
    other.is_dirty_ = false;
    return *this;
}

void PageGuard::drop() {
    if (bpm_ != nullptr && page_ != nullptr) {
        bpm_ -> unpin_page(page_->get_page_id(), is_dirty_);
    }
    bpm_ = nullptr;
    page_ = nullptr;
    is_dirty_ = false;
}

} // namespace db