#include "linalg/kernel/kernel.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/product/absorb.hpp"

#include <array>
#include <cstddef>
#include <span>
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

template <typename T>
[[noreturn]] void refuse_size(std::string_view operation,
                              std::string_view what,
                              T have,
                              std::string_view relation,
                              T want)
{
    refuse(operation,
           std::string(what) + " are " + text_of(have) + std::string(relation) + text_of(want));
}

template <typename T>
inline void match(std::string_view operation, std::string_view what, T have, T want)
{
    if (have != want)
    {
        refuse_size(operation, what, have, ", not ", want);
    }
}

inline void at_least(std::string_view operation, std::string_view what, Index have, Index least)
{
    if (have < least)
    {
        refuse_size(operation, what, have, ", below ", least);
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

void check_triangle(std::string_view operation, Tile<const Real> l, Tile<const Real> b)
{
    at_least(operation, "l rows", l.rows(), l.columns());
    match(operation, "b rows", b.rows(), l.rows());
}

void check_inside(std::string_view operation, std::string_view what, Rows indices, Index bound)
{
    for (const Index index : indices)
    {
        if (index < 0 || index >= bound)
        {
            const std::string kind(what);
            const std::string range = text_of(bound) + " " + kind + "s";
            refuse(operation, kind + " " + text_of(index) + " is outside " + range);
        }
    }
}

void check_rows(std::string_view operation, Rows rows, Index bound)
{
    check_inside(operation, "row", rows, bound);
}

void check_moved(std::string_view operation, Rows rows, Index count, Index from, Index to)
{
    match(operation, "rows", rows.size(), to_size(count));
    match(operation, "to columns", to, from);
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

void check_places(std::string_view operation, Rows rows, Rows places, Index bound)
{
    check_rows(operation, rows, to_index(places.size()));
    if (rows.empty())
    {
        return;
    }
    const Index first = places[to_size(rows.front())];
    Index last = first;
    for (const Index row : rows.subspan(1))
    {
        const Index place = places[to_size(row)];
        if (place <= last)
        {
            refuse(operation, "place " + text_of(place) + " follows " + text_of(last));
        }
        last = place;
    }
    check_inside(operation, "place", std::array{first, last}, bound);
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

void Kernel::forward(Tile<const Real> l, Tile<Real> b)
{
    check_triangle("forward", l, b);
    do_forward(l, b);
}

void Kernel::backward(Tile<const Real> l, Tile<Real> b)
{
    check_triangle("backward", l, b);
    do_backward(l, b);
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

void Kernel::extend_add(Tile<const Real> child, Rows map, Tile<Real> parent)
{
    const std::string_view operation = "extend_add";
    at_least(operation, "child rows", child.rows(), child.columns());
    at_least(operation, "parent rows", parent.rows(), parent.columns());
    match(operation, "map entries", map.size(), to_size(child.rows()));
    check_rows(operation, map, parent.rows());
    check_inside(operation, "column", map.first(to_size(child.columns())), parent.columns());
    do_extend_add(child, map, parent);
}

void Kernel::absorb(Tile<Real> target, std::span<const Factored> sources, Rows places)
{
    const std::string_view operation = "absorb";
    at_least(operation, "target rows", target.rows(), target.columns());
    for (const Factored &source : sources)
    {
        match(operation, "l rows", to_size(source.l.rows()), source.rows.size());
        check_diagonal(operation, source.d, source.l.columns());
        check_places(operation, source.rows, places, target.rows());
    }
    do_absorb({.target = target,
               .sources = sources,
               .places = places,
               .first = 0,
               .last = target.columns()});
}

void Kernel::gather(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    const std::string_view operation = "gather";
    check_moved(operation, rows, to.rows(), from.columns(), to.columns());
    check_rows(operation, rows, from.rows());
    do_gather(from, rows, to);
}

void Kernel::scatter(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    const std::string_view operation = "scatter";
    check_moved(operation, rows, from.rows(), from.columns(), to.columns());
    check_rows(operation, rows, to.rows());
    do_scatter(from, rows, to);
}

void Kernel::scatter_add(Tile<const Real> from, Rows rows, Tile<Real> to)
{
    const std::string_view operation = "scatter_add";
    check_moved(operation, rows, from.rows(), from.columns(), to.columns());
    check_rows(operation, rows, to.rows());
    do_scatter_add(from, rows, to);
}

void Kernel::Unchecked::update(Kernel &kernel,
                               Tile<Real> target,
                               Tile<const Real> l,
                               Tile<const Real> w)
{
    kernel.do_update(target, l, w);
}

void Kernel::Unchecked::schur(Kernel &kernel,
                              Tile<Real> target,
                              Tile<const Real> l,
                              Tile<const Real> w)
{
    kernel.do_schur(target, l, w);
}

void Kernel::Unchecked::forward(Kernel &kernel, Tile<const Real> l, Tile<Real> b)
{
    kernel.do_forward(l, b);
}

void Kernel::Unchecked::backward(Kernel &kernel, Tile<const Real> l, Tile<Real> b)
{
    kernel.do_backward(l, b);
}

void Kernel::Unchecked::divide_rows(Kernel &kernel, Tile<Real> tile, const Diagonal &d)
{
    kernel.do_divide_rows(tile, d);
}

void Kernel::Unchecked::divide_columns(Kernel &kernel, Tile<Real> tile, const Diagonal &d)
{
    kernel.do_divide_columns(tile, d);
}

void Kernel::Unchecked::extend_add(Kernel &kernel,
                                   Tile<const Real> child,
                                   Rows map,
                                   Tile<Real> parent)
{
    kernel.do_extend_add(child, map, parent);
}

void Kernel::Unchecked::absorb(Kernel &kernel, const Absorption &absorption)
{
    kernel.do_absorb(absorption);
}

void Kernel::Unchecked::gather(Kernel &kernel, Tile<const Real> from, Rows rows, Tile<Real> to)
{
    kernel.do_gather(from, rows, to);
}

void Kernel::Unchecked::scatter(Kernel &kernel, Tile<const Real> from, Rows rows, Tile<Real> to)
{
    kernel.do_scatter(from, rows, to);
}

void Kernel::Unchecked::scatter_add(Kernel &kernel, Tile<const Real> from, Rows rows, Tile<Real> to)
{
    kernel.do_scatter_add(from, rows, to);
}

}
