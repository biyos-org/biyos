#include "linalg/quotient/estimates.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <algorithm>

namespace biyos::linalg::quotient
{

void Estimates::prepare(Index size)
{
    least_.assign(to_size(size), 0);
    most_.assign(to_size(size), 0);
    pending_.assign(to_size(size), kNone);
    ragged_.assign(to_size(size), false);
    covered_.assign(to_size(size), false);
}

void Estimates::start(Index node, Index degree) noexcept
{
    least_[to_size(node)] = degree;
    most_[to_size(node)] = degree;
    pending_[to_size(node)] = kNone;
    ragged_[to_size(node)] = false;
    covered_[to_size(node)] = false;
}

void Estimates::touch(Index node, const Touch &change) noexcept
{
    const auto i = to_size(node);
    const Offset least = Offset{least_[i]} - change.pivots;
    const Offset most = Offset{most_[i]} + change.beside;
    least_[i] = static_cast<Index>((std::max)(least, change.beside));
    most_[i] = static_cast<Index>((std::min)(most, change.most));
    ragged_[i] = pending_[i] != kNone;
    pending_[i] = change.element;
    covered_[i] = true;
}

void Estimates::narrow(Index node, Offset least, Offset most) noexcept
{
    const auto i = to_size(node);
    least_[i] = static_cast<Index>((std::max)(Offset{least_[i]}, least));
    most_[i] = static_cast<Index>((std::min)(Offset{most_[i]}, most));
}

void Estimates::lower(Index node, Index weight) noexcept
{
    least_[to_size(node)] -= weight;
    most_[to_size(node)] -= weight;
}

void Estimates::read(Index node) noexcept
{
    ragged_[to_size(node)] = false;
}

void Estimates::release(Index node) noexcept
{
    pending_[to_size(node)] = kNone;
}

}
