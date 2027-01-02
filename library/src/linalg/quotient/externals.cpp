#include "linalg/quotient/externals.hpp"

#include "core/numbers.hpp"

namespace biyos::linalg::quotient
{

void Externals::prepare(Index size)
{
    met_.prepare(size);
    outside_.assign(to_size(size), 0);
}

void Externals::renew() noexcept
{
    met_.renew();
}

}
