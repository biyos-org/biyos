#include "linalg/front/refusals.hpp"

#include "core/numbers.hpp"
#include "linalg/front/window.hpp"

#include <cmath>
#include <span>
#include <vector>

namespace biyos::linalg
{

namespace
{

void move(Refusal &refusal, const Window &window, const Window::Change &change) noexcept
{
    const Index c = window.place_of(refusal.column);
    const Index witness = window.place_of(refusal.witness);
    refusal.diagonal -= change.at(c, c);
    if (witness >= window.first())
    {
        refusal.entry -= change.at(witness, c);
    }
}

}

void Refusals::prepare(Index largest)
{
    refusals_.reserve(to_size(largest));
}

void Refusals::clear()
{
    refusals_.clear();
}

void Refusals::add(const Refusal &refusal)
{
    refusals_.push_back(refusal);
}

std::span<Refusal> Refusals::follow(const Window &window)
{
    if (refusals_.empty())
    {
        return {};
    }
    const auto gone = [&](const Refusal &refusal)
    { return window.place_of(refusal.column) < window.first(); };
    std::erase_if(refusals_, gone);
    const Window::Change change = window.change();
    for (Refusal &refusal : refusals_)
    {
        move(refusal, window, change);
    }
    return refusals_;
}

Refusal *Refusals::lapsed()
{
    Refusal *best = nullptr;
    Real most = 0.0;
    for (Refusal &refusal : refusals_)
    {
        if (refusal.stands)
        {
            continue;
        }
        const Real share = std::abs(refusal.diagonal) / std::abs(refusal.entry);
        if (best == nullptr || share > most)
        {
            best = &refusal;
            most = share;
        }
    }
    return best;
}

Refusal *Refusals::oldest(Index first)
{
    Refusal *best = nullptr;
    for (Refusal &refusal : refusals_)
    {
        if (refusal.turn < (best == nullptr ? first : best->turn))
        {
            best = &refusal;
        }
    }
    return best;
}

}
