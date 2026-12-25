#include "linalg/lu/elimination/phases.hpp"

#include "linalg/lu/elimination/load.hpp"
#include "linalg/lu/elimination/search.hpp"
#include "linalg/lu/elimination/singletons.hpp"

#include <optional>

namespace biyos::linalg::lu
{

namespace
{

constexpr Offset kVisits = 5;

Room nucleus(Elimination &elimination, Real u)
{
    std::optional<Pick> pick = search(elimination, u);
    while (pick)
    {
        const Room room = pivot(elimination, pick->row, pick->position);
        if (room == Room::Short)
        {
            return room;
        }
        pick = search(elimination, u);
    }
    return Room::Enough;
}

}

Room eliminate(Elimination &elimination,
               const Source &source,
               std::span<const Index> chosen,
               Rule rule,
               Capacities &capacities)
{
    const Index size = source.columns.height();
    elimination.entries = entries_of(source, chosen);
    widen(capacities, elimination.entries, size);
    reset(elimination, size, capacities);
    load(elimination, source, chosen, rule.small);
    logicals(elimination, source, chosen);
    Room room = singleton_columns(elimination);
    if (room == Room::Enough)
    {
        room = singleton_rows(elimination);
    }
    if (room == Room::Enough)
    {
        room = nucleus(elimination, rule.u);
    }
    if (room == Room::Enough)
    {
        close(elimination.factors);
    }
    return room;
}

void deficiency_of(const Elimination &elimination, Deficiency &deficiency)
{
    const States &states = elimination.active.states;
    deficiency.rejected.clear();
    deficiency.unpivoted.clear();
    for (std::size_t t = 0; t < states.positions.size(); ++t)
    {
        if (states.positions[t] != State::Pivoted)
        {
            deficiency.rejected.push_back(to_index(t));
        }
    }
    for (std::size_t i = 0; i < states.rows.size(); ++i)
    {
        if (states.rows[i] != State::Pivoted)
        {
            deficiency.unpivoted.push_back(to_index(i));
        }
    }
}

Offset visits_of(const Elimination &elimination) noexcept
{
    const Factors &factors = elimination.factors;
    Offset visits = elimination.entries;
    for (Index k = 0; k < steps_of(elimination); ++k)
    {
        const Offset lower = to_offset(indices_of(factors.lower, k).size());
        const Offset upper = to_offset(indices_of(factors.upper, k).size());
        visits += (lower + 1) * (upper + 1);
    }
    return kVisits * visits;
}

}
