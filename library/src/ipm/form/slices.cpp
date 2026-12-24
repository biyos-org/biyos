#include "ipm/form/slices.hpp"

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "ipm/block/block.hpp"
#include "ipm/form/layout.hpp"
#include "ipm/form/problem.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos::ipm
{

namespace
{

Bounds bounds_of(Carrier carrier, const Problem &problem)
{
    switch (carrier)
    {
    case Carrier::Variable:
        return problem.variable_bounds();
    case Carrier::Row:
        return problem.row_bounds();
    }
    return problem.variable_bounds();
}

std::string member_fault(const Member &member, const Problem &problem)
{
    const Bounds bounds = bounds_of(member.carrier, problem);
    if (member.index < 0 || to_size(member.index) >= bounds.lower.size())
    {
        return "has an index out of range";
    }
    if (!std::isfinite(member.sign) || is_zero(member.sign))
    {
        return "has a sign that is zero or not finite";
    }
    if (!std::isfinite(member.offset))
    {
        return "has an offset that is not finite";
    }
    const std::size_t at = to_size(member.index);
    return pinned(bounds.lower[at], bounds.upper[at]) ? "is pinned" : "";
}

Index column_of(const Member &member, const Layout &layout) noexcept
{
    const std::size_t at = to_size(member.index);
    switch (member.carrier)
    {
    case Carrier::Variable:
        return layout.variables.slots[at];
    case Carrier::Row:
        return to_index(layout.variables.members.size()) + layout.rows.slots[at];
    }
    return kNone;
}

Selection selection_of(std::span<const Member> members, const Layout &layout)
{
    Selection selection;
    for (const Member &member : members)
    {
        selection.columns.push_back(column_of(member, layout));
        selection.signs.push_back(member.sign);
        selection.offsets.push_back(member.offset);
    }
    return selection;
}

}

std::string cone_fault(const Conic &cone, const Problem &problem)
{
    const std::string fault =
        dimension_fault(cone.kind, cone.members.size(), cone.parameters.size());
    if (!fault.empty())
    {
        return fault;
    }
    for (std::size_t m = 0; m < cone.members.size(); ++m)
    {
        const std::string member = member_fault(cone.members[m], problem);
        if (!member.empty())
        {
            return "member " + text_of(m) + " " + member;
        }
    }
    return "";
}

std::vector<Slice> slices_of(std::span<const Conic> cones, const Layout &layout)
{
    std::vector<Slice> slices;
    slices.reserve(cones.size());
    for (const Conic &cone : cones)
    {
        slices.push_back({.kind = cone.kind,
                          .parameters = cone.parameters,
                          .selection = selection_of(cone.members, layout)});
    }
    return slices;
}

}
