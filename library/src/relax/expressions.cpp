#include "relax/expressions.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/curvature/curvature.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"

#include <vector>

namespace biyos::relax
{

namespace
{

bool is_semi(VariableKind kind) noexcept
{
    switch (kind)
    {
    case VariableKind::SemiContinuous:
    case VariableKind::SemiInteger:
        return true;
    case VariableKind::Continuous:
    case VariableKind::Binary:
    case VariableKind::Integer:
        return false;
    }
    return false;
}

Interval interval_of(const Variable &variable, Band own, const Tolerances &tolerances) noexcept
{
    const auto [lower, upper] = tolerances.accepted(variable.lower, variable.upper, own);
    const Interval box(lower, upper);
    return is_semi(variable.kind) ? hull(box, Interval::point(0.0)) : box;
}

std::vector<Interval> box_of(const Model &model, const Tolerances &tolerances)
{
    std::vector<Interval> box;
    box.reserve(to_size(model.n_variables()));
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Band own = band_of(model.tolerance_of(Family::Variable, j));
        box.push_back(interval_of(model.variable(j), own, tolerances));
    }
    return box;
}

}

Shapes shapes_of(const Model &model, const Tolerances &tolerances)
{
    const Graph &graph = model.graph();
    const std::vector<Interval> box = box_of(model, tolerances);
    std::vector<Interval> nodes(to_size(graph.size()), Interval::entire());
    enclose(graph, box, tolerances, nodes);
    Shapes shapes(graph);
    shapes.classify(graph, nodes);
    return shapes;
}

}
