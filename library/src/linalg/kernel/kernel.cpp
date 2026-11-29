#include "linalg/kernel/kernel.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/tile.hpp"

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

void match(std::string_view operation, std::string_view what, Index have, Index want)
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

}
