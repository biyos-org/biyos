#include "linalg/kernel/kernel.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/tile.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace biyos::linalg
{

namespace
{

[[noreturn]] void refuse(std::string_view operation, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, "kernel", std::string(operation) + ": " + reason);
}

template <typename T> void match(std::string_view operation, std::string_view what, T have, T want)
{
    if (have != want)
    {
        refuse(operation, std::string(what) + " are " + text_of(have) + ", not " + text_of(want));
    }
}

void at_least(std::string_view operation, std::string_view what, Index have, Index least)
{
    if (have < least)
    {
        refuse(operation,
               std::string(what) + " are " + text_of(have) + ", below " + text_of(least));
    }
}

void check_product(std::string_view operation,
                   Tile<const Real> target,
                   Tile<const Real> l,
                   Tile<const Real> w)
{
    match(operation, "l rows", l.rows(), target.rows());
    match(operation, "w rows", w.rows(), target.columns());
    match(operation, "w columns", w.columns(), l.columns());
}

void check_diagonal(std::string_view operation, const Diagonal &d, Index p)
{
    match(operation, "diagonal entries", d.main.size(), to_size(p));
    match(operation, "below entries", d.below.size(), to_size(p));
    std::size_t sum = 0;
    for (const Index size : d.sizes)
    {
        if (size != 1 && size != 2)
        {
            refuse(operation, "pivot size is " + text_of(size) + ", not 1 or 2");
        }
        sum += to_size(size);
    }
    match(operation, "pivot sizes", sum, to_size(p));
}

}

void Kernel::update(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    check_product("update", target, l, w);
    do_update(target, l, w);
}

void Kernel::schur(Tile<Real> target, Tile<const Real> l, Tile<const Real> w)
{
    const std::string_view operation = "schur";
    at_least(operation, "target rows", target.rows(), target.columns());
    check_product(operation, target, l, w);
    do_schur(target, l, w);
}

void Kernel::divide_rows(Tile<Real> tile, const Diagonal &d)
{
    check_diagonal("divide_rows", d, tile.columns());
    do_divide_rows(tile, d);
}

void Kernel::divide_columns(Tile<Real> tile, const Diagonal &d)
{
    check_diagonal("divide_columns", d, tile.rows());
    do_divide_columns(tile, d);
}

}
