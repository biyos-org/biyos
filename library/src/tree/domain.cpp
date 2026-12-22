#include "tree/domain.hpp"

#include "core/env/error.hpp"
#include "core/memory/room.hpp"
#include "core/text/text.hpp"

#include <string>
#include <string_view>

namespace biyos::tree
{

namespace
{

constexpr std::string_view kObject = "tree box";

bool tightens(const Change &change, Real bound) noexcept
{
    switch (change.side)
    {
    case Side::Lower:
        return change.value >= bound;
    case Side::Upper:
        return change.value <= bound;
    }
    return false;
}

std::string described(const Change &change)
{
    const std::string side = change.side == Side::Lower ? "lower" : "upper";
    return side + " bound of column " + text_of(change.column) + " loosened to " +
           text_of(change.value);
}

Error internal(const std::string &message)
{
    return Error(ErrorKind::Internal, std::string(kObject), message);
}

}

Box::Box(std::span<const Real> lower, std::span<const Real> upper)
    : bounds_{.lower = {lower.begin(), lower.end()}, .upper = {upper.begin(), upper.end()}},
      draft_(bounds_)
{
    if (lower.size() != upper.size())
    {
        throw internal("bound arrays differ in length");
    }
}

void Box::check(std::span<const Change> changes)
{
    for (const Change &change : changes)
    {
        if (change.column < 0 || to_size(change.column) >= bounds_.lower.size())
        {
            throw internal("column " + text_of(change.column) + " out of range");
        }
        draft_.of(change) = bounds_.of(change);
    }
    for (const Change &change : changes)
    {
        Real &bound = draft_.of(change);
        if (!tightens(change, bound))
        {
            throw internal(described(change));
        }
        bound = change.value;
    }
}

void Box::reserve(std::size_t changes)
{
    reserve_more(trail_, changes);
}

void Box::apply(std::span<const Change> changes)
{
    check(changes);
    reserve(changes.size());
    for (const Change &change : changes)
    {
        Real &bound = bounds_.of(change);
        trail_.push_back({.column = change.column, .side = change.side, .value = bound});
        bound = change.value;
    }
}

void Box::undo(Index count)
{
    if (count < 0 || to_size(count) > trail_.size())
    {
        throw internal("undo past the root");
    }
    for (Index k = 0; k < count; ++k)
    {
        const Change &old = trail_.back();
        bounds_.of(old) = old.value;
        trail_.pop_back();
    }
}

std::span<const Real> Box::lower() const noexcept
{
    return bounds_.lower;
}

std::span<const Real> Box::upper() const noexcept
{
    return bounds_.upper;
}

Real &Box::Bounds::of(const Change &change) noexcept
{
    std::vector<Real> &side = change.side == Side::Lower ? lower : upper;
    return side[to_size(change.column)];
}

}
