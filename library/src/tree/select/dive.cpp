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
}

void Dive::open(const Entry &entry)
{
    fallback_->open(entry);
    if (entry.parent != parent_)
    {
        children_.clear();
        parent_ = entry.parent;
    }
    children_.push_back(entry.slot);
}

void Dive::close(const Entry &entry)
{
    fallback_->close(entry);
    std::erase(children_, entry.slot);
}

std::optional<Index> Dive::next(Real incumbent) const
{
    if (incumbent < kInfinity || children_.empty())
    {
        return fallback_->next(incumbent);
    }
    return children_.front();
}

}
