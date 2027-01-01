#include "linalg/front/window.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/interchange.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/exchanges.hpp"
#include "linalg/front/step.hpp"
#include "linalg/kernel/kernel.hpp"

#include <algorithm>
#include <numeric>
#include <span>
#include <utility>

namespace biyos::linalg
{

void Window::Room::prepare(Index largest)
{
    permutation.assign(to_size(largest), 0);
    places.assign(to_size(largest), 0);
    panel.assign(to_size(kPending) * to_size(largest), 0.0);
    exchanges.prepare(largest);
}

Window::Window(Kernel &kernel, Tile<Real> front, Index summed, Room &room)
    : kernel_(kernel), front_(front),
      permutation_(std::span(room.permutation).first(to_size(summed))),
      places_(std::span(room.places).first(to_size(summed))),
      panel_(room.panel, {front.rows(), kPending}, (std::max)(front.rows(), 1)),
      exchanges_(room.exchanges)
{
    exchanges_.start();
    std::iota(permutation_.begin(), permutation_.end(), Index{0});
    std::iota(places_.begin(), places_.end(), Index{0});
}

Window::Change Window::change() const
{
    const Shape shape{front_.rows(), first_ - last_};
    return {.left = front_.part(0, last_, shape),
            .right = panel_.part(0, pending() - shape.columns, shape)};
}

void Window::open(Index count)
{
    flush();
    end_ = (std::min)(summed(), first_ + count);
}

Index Window::bring(Index c)
{
    check(c, summed());
    if (c < current())
    {
        return c;
    }
    const Index to = end_;
    swap(to, c);
    refresh(to);
    ++end_;
    return to;
}

void Window::exchange(Index i, Index j)
{
    check(i, current());
    check(j, current());
    swap(i, j);
}

void Window::eliminate(const Diagonal &d)
{
    const auto size = to_index(d.main.size());
    check(first_ + size - 1, current());
    reserve(size);
    end_ = (std::max)(end_, first_ + size);
    const Tile<Real> inside = front_.part(0, 0, {front_.rows(), end_});
    const Tile<Real> copies = panel_.part(0, pending(), {front_.rows(), size});
    apply_pivot(kernel_, inside, first_, d, copies);
    last_ = first_;
    first_ += size;
}

void Window::skip()
{
    check(first_, current());
    reserve(1);
    end_ = (std::max)(end_, first_ + 1);
    std::ranges::fill(front_.column(first_).subspan(to_size(first_)), 0.0);
    if (pending() == 0)
    {
        base_ = first_ + 1;
    }
    else
    {
        std::ranges::fill(panel_.column(pending()), 0.0);
    }
    ++first_;
    last_ = first_;
}

void Window::flush()
{
    const Shape rest{front_.rows() - end_, front_.columns() - end_};
    if (pending() > 0 && rest.columns > 0)
    {
        kernel_.schur(front_.part(end_, end_, rest),
                      front_.part(end_, base_, {rest.rows, pending()}),
                      panel_.part(end_, 0, {rest.columns, pending()}));
    }
    base_ = first_;
    last_ = first_;
    end_ = first_;
}

void Window::close()
{
    flush();
    exchanges_.settle(front_);
}

void Window::refuse(Index c, Index limit) const
{
    throw Error(ErrorKind::Internal,
                "front window",
                "column " + text_of(c) + " is outside " + text_of(first_) + " to " +
                    text_of(limit));
}

void Window::swap(Index i, Index j)
{
    if (i == j)
    {
        return;
    }
    const Shape open{front_.rows() - base_, front_.columns() - base_};
    interchange(front_.part(base_, base_, open), i - base_, j - base_);
    exchanges_.defer(front_, i, j, base_);
    std::swap(permutation_[to_size(i)], permutation_[to_size(j)]);
    places_[to_size(permutation_[to_size(i)])] = i;
    places_[to_size(permutation_[to_size(j)])] = j;
    for (Index q = 0; q < pending(); ++q)
    {
        std::swap(panel_.at(i, q), panel_.at(j, q));
    }
}

void Window::refresh(Index c)
{
    if (pending() == 0)
    {
        return;
    }
    const Index rest = front_.rows() - c;
    kernel_.update(front_.part(c, c, {rest, 1}),
                   front_.part(c, base_, {rest, pending()}),
                   panel_.part(c, 0, {1, pending()}));
}

void Window::reserve(Index size)
{
    if (pending() + size > kPending)
    {
        flush();
    }
}

}
