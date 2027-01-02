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

}
