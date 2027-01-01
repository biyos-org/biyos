#include "tree/select/dive.hpp"

#include "core/numeric/limits.hpp"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace biyos::tree
{

Dive::Dive(std::unique_ptr<NodeSelector> fallback) : fallback_(std::move(fallback)) {}

void Dive::start(Depths depths)
{
    fallback_->start(depths);
    reach_ = depths.reach;
}

void Dive::open(const Entry &entry)
{
    fallback_->open(entry);
    if (entry.parent != parent_)
    {
        children_.clear();
        parent_ = entry.parent;
    }
    children_.push_back(entry);
}

void Dive::close(const Entry &entry)
{
    fallback_->close(entry);
    if (descending() && children_.front().slot == entry.slot)
    {
        children_.erase(children_.begin());
        return;
    }
    children_.clear();
    top_ = entry.depth;
}

std::optional<Index> Dive::next(Real incumbent) const
{
    if (incumbent < kInfinity || !descending())
    {
        return fallback_->next(incumbent);
    }
    return children_.front().slot;
}

bool Dive::descending() const noexcept
{
    return !children_.empty() && children_.front().depth <= top_ + reach_;
}

}
