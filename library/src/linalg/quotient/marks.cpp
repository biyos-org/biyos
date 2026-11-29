#include "linalg/quotient/marks.hpp"

#include "core/numbers.hpp"

namespace biyos::linalg::quotient
{

void Marks::prepare(Index size)
{
    current_ = 1;
    stamps_.assign(to_size(size), 0);
}

void Marks::renew() noexcept
{
    ++current_;
}

void Marks::set(Index node) noexcept
{
    stamps_[to_size(node)] = current_;
}

bool Marks::has(Index node) const noexcept
{
    return stamps_[to_size(node)] == current_;
}

}
