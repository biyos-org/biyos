#include "samples.hpp"

#include "biyos/biyos.h"
#include "boxes.hpp"
#include "builders.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "random.hpp"

#include <array>
#include <cstddef>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

constexpr std::size_t kLargestSize = 4;
constexpr std::size_t kLargestRoot = 3;
constexpr std::array kKinds{
    VariableKind::Continuous,
    VariableKind::Binary,
    VariableKind::Integer,
};
constexpr std::array kPlain{1.0, -1.0, 2.0, -0.5, 3.0};

class Sketch
{
  public:
    explicit Sketch(Engine &engine) : engine_(engine) {}

    Model draw();

  private:
    bool once_in(std::size_t n) { return pick(engine_, n) == 0; }
    std::size_t some(std::size_t largest) { return 1 + pick(engine_, largest); }
    Index column() { return to_index(pick(engine_, to_size(model_.n_variables()))); }
    Real coefficient();
    Variable variable();
    Offset factor();
    Offset term();
    Offset root();
    Linear linear();
    Quadratic quadratic();
    void add_function();
    void add_record(Index function);
    void set_tolerance(Family family, Index index);

    Engine &engine_;
    Model model_;
    std::vector<Offset> factors_;
    std::vector<Offset> terms_;
};

Real Sketch::coefficient()
{
    return once_in(3) ? 4.0 * unit(engine_) - 2.0 : kPlain[pick(engine_, kPlain.size())];
}

Variable Sketch::variable()
{
    const VariableKind kind = kKinds[pick(engine_, kKinds.size())];
    if (kind == VariableKind::Binary)
    {
        return {.kind = kind, .lower = 0.0, .upper = 1.0};
    }
    const Interval box = draw_box(engine_);
    return {.kind = kind,
            .lower = once_in(4) ? -kInfinity : box.lower(),
            .upper = once_in(4) ? kInfinity : box.upper()};
}

Offset Sketch::factor()
{
    if (!factors_.empty() && once_in(3))
    {
        return factors_[pick(engine_, factors_.size())];
    }
    const Offset node = leaf(model_, column());
    Addends addends{{node, coefficient()}};
    const Offset other = leaf(model_, column());
    if (other != node && once_in(2))
    {
        addends.emplace_back(other, coefficient());
    }
    factors_.push_back(sum(model_, once_in(2) ? 0.0 : coefficient(), addends));
    return factors_.back();
}

Offset Sketch::term()
{
    if (!terms_.empty() && once_in(4))
    {
        return terms_[pick(engine_, terms_.size())];
    }
    const Offset left = factor();
    const Offset node =
        once_in(3) ? square(model_, left) : product(model_, {left, factor()}, coefficient());
    terms_.push_back(node);
    return node;
}

Offset Sketch::root()
{
    Addends addends;
    for (std::size_t k = some(kLargestRoot); k > 0; --k)
    {
        addends.emplace_back(term(), coefficient());
    }
    const Offset node = sum(model_, coefficient(), addends);
    terms_.push_back(node);
    return once_in(4) ? model_.add_node(BIYOS_OP_NEG, std::array{node}, {}) : node;
}

Linear Sketch::linear()
{
    Linear terms;
    for (Index j = 0; j < model_.n_variables(); ++j)
    {
        if (once_in(3))
        {
            terms.push_back({.variable = j, .coefficient = coefficient()});
        }
    }
    return terms;
}

Quadratic Sketch::quadratic()
{
    Quadratic terms;
    for (Index row = 0; row < model_.n_variables(); ++row)
    {
        for (Index column = row; column < model_.n_variables(); ++column)
        {
            if (once_in(3))
            {
                terms.push_back({.row = row, .column = column, .coefficient = coefficient()});
            }
        }
    }
    return terms;
}

void Sketch::add_function()
{
    const Index function = test::add_function(model_, linear(), quadratic());
    model_.set_constants(std::array{function}, std::array{coefficient()});
    if (once_in(2))
    {
        model_.attach_expressions(std::array{function}, std::array{root()});
    }
    add_record(function);
}

void Sketch::add_record(Index function)
{
    const Real side = coefficient();
    const std::array rows{
        Constraint{.function = function, .lower = -kInfinity, .upper = side},
        Constraint{.function = function, .lower = side, .upper = kInfinity},
        Constraint{.function = function, .lower = side, .upper = side + 1.0},
        Constraint{.function = function, .lower = side, .upper = side},
        Constraint{.function = function, .lower = -kInfinity, .upper = kInfinity},
    };
    const std::size_t drawn = pick(engine_, rows.size() + 1);
    if (drawn == rows.size())
    {
        add_objective(model_, function, kSenses[pick(engine_, kSenses.size())]);
        return;
    }
    model_.add_constraints(std::array{rows[drawn]});
    set_tolerance(Family::Constraint, model_.n_constraints() - 1);
}

void Sketch::set_tolerance(Family family, Index index)
{
    const std::array indices{index};
    const std::array values{unit(engine_)};
    if (once_in(3))
    {
        model_.set_tolerances(family, indices, values, {});
    }
    if (once_in(3))
    {
        model_.set_tolerances(family, indices, {}, values);
    }
}

Model Sketch::draw()
{
    for (std::size_t k = some(kLargestSize); k > 0; --k)
    {
        model_.add_variables(std::array{variable()});
        set_tolerance(Family::Variable, model_.n_variables() - 1);
    }
    for (std::size_t k = some(kLargestSize); k > 0; --k)
    {
        add_function();
    }
    return std::move(model_);
}

}

Model draw_model(Engine &engine)
{
    return Sketch(engine).draw();
}

}
