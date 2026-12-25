#include "fixture.hpp"

#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "propagate/fbbt.hpp"

#include <array>
#include <string>
#include <string_view>

using biyos::Index;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::VariableKind;

Variable biyos::test::continuous(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Continuous, .lower = lower, .upper = upper};
}

Variable biyos::test::integer(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Integer, .lower = lower, .upper = upper};
}

biyos::test::Box biyos::test::box_of(const Model &model)
{
    Box box;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        box.lower.push_back(model.variable(j).lower);
        box.upper.push_back(model.variable(j).upper);
    }
    return box;
}

Index biyos::test::add_function(Model &model,
                                Real constant,
                                const Linear &linear,
                                const Quadratic &quadratic)
{
    const Index function = model.n_functions();
    const std::array<Index, 1> functions{function};
    const std::array<Offset, 2> linear_starts{0, to_offset(linear.size())};
    model.add_functions(std::array{constant}, linear_starts, linear);
    const std::array<Offset, 2> quadratic_starts{0, to_offset(quadratic.size())};
    model.add_quadratic_terms(functions, quadratic_starts, quadratic);
    return function;
}

Index biyos::test::add_expression(Model &model, Offset root, const Linear &linear)
{
    const Index function = add_function(model, 0.0, linear, {});
    model.attach_expressions(std::array{function}, std::array{root});
    return function;
}

void biyos::test::add_row(Model &model, Index function, Real lower, Real upper)
{
    model.add_constraints(
        std::array{Constraint{.function = function, .lower = lower, .upper = upper}});
}

std::string biyos::test::field_of(const Event &event, std::string_view name)
{
    for (const Field &field : event.fields)
    {
        if (field.name == name)
        {
            return field.value;
        }
    }
    return "";
}

void biyos::test::FbbtTest::SetUp()
{
    const auto iteration = [this](const Event &event) { iterations_.push_back(event); };
    const auto message = [this](const Event &event) { messages_.push_back(event); };
    env_.events().add_hook(EventKind::Iteration, EventLevel::Info, iteration);
    env_.events().add_hook(EventKind::Message, EventLevel::Info, message);
}

biyos::propagate::Tightening biyos::test::FbbtTest::tighten(const Model &model,
                                                            Box &box,
                                                            const Deadline *deadline)
{
    const propagate::Fbbt fbbt(model, Lookup(env_.options()));
    const Timing timing{.stream = env_.stream(), .tree = tree_};
    return fbbt.tighten({.lower = box.lower, .upper = box.upper}, timing, deadline);
}

void biyos::test::FbbtTest::set_passes(int passes)
{
    env_.options().set_int(Option::PropPasses, passes);
}

biyos::Tolerances biyos::test::FbbtTest::tolerances() const
{
    return Tolerances(Lookup(env_.options()));
}
