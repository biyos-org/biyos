#include "biyos/biyos.h"
#include "builders.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "model/model.hpp"
#include "relax/extended/scope.hpp"
#include "units.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using biyos::Complement;
using biyos::ConeKind;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::Indicator;
using biyos::kInfinity;
using biyos::Member;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::SpecialOrderedSetKind;
using biyos::Variable;
using biyos::VariableKind;
using biyos::relax::refusal;
using biyos::relax::used_functions;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_objective;
using biyos::test::add_row;
using biyos::test::continuous;
using biyos::test::difference;
using biyos::test::leaf;
using biyos::test::plane;
using biyos::test::power;
using biyos::test::product;
using biyos::test::shifted;
using biyos::test::square;
using biyos::test::unit_powers;

namespace
{

constexpr std::array<Offset, 2> kOne{0, 1};
constexpr std::string_view kOutside = "an operator outside";
constexpr std::string_view kDegree = "degree two";

Model ruled()
{
    Model model = plane();
    add_row(model, add_function(model, {{.variable = 0, .coefficient = 1.0}}, {}), 0.0, 1.0);
    return model;
}

std::string reason_of(const Model &model)
{
    const std::optional<Error> error = refusal(model);
    if (!error)
    {
        return "";
    }
    EXPECT_EQ(error->kind(), ErrorKind::Unsupported);
    return error->what();
}

bool names(const Model &model, std::string_view part)
{
    const std::string reason = reason_of(model);
    return reason.find(part) != std::string::npos;
}

Model with_root(Model model, Offset root)
{
    add_row(model, add_expression(model, root, {}), -kInfinity, 1.0);
    return model;
}

Offset sine(Model &model, Offset node)
{
    return model.add_node(BIYOS_OP_SIN, std::array{node}, {});
}

Model of_kind(VariableKind kind)
{
    Model model = plane();
    model.add_variables(std::array{Variable{.kind = kind, .lower = 0.0, .upper = 1.0}});
    return model;
}

}

TEST(ScopeTest, Empty)
{
    EXPECT_EQ(reason_of(Model()), "");
    EXPECT_TRUE(used_functions(Model()).empty());
}

TEST(ScopeTest, UsedFunctions)
{
    Model model = plane();
    for (int k = 0; k < 4; ++k)
    {
        add_function(model, {}, {});
    }
    add_row(model, 3, -kInfinity, 1.0);
    add_row(model, 1, -kInfinity, kInfinity);
    add_row(model, 3, 0.0, kInfinity);
    add_objective(model, 0, ObjectiveSense::Minimize);
    EXPECT_EQ(used_functions(model), (std::vector<Index>{0, 3}));
}

TEST(ScopeTest, QuadraticRoot)
{
    Model bilinear = plane();
    const Offset factors = product(bilinear, {shifted(bilinear, 0), shifted(bilinear, 1)});
    EXPECT_EQ(reason_of(with_root(bilinear, factors)), "");
    Model squared = plane();
    const Offset root = square(squared, shifted(squared, 0));
    EXPECT_EQ(reason_of(with_root(squared, root)), "");
}

TEST(ScopeTest, CubicRoot)
{
    Model three = plane();
    const Offset x = shifted(three, 0);
    const Offset root = product(three, {x, shifted(three, 1), x});
    const Model cubic = with_root(three, root);
    EXPECT_TRUE(names(cubic, "function 0")) << reason_of(cubic);
    EXPECT_TRUE(names(cubic, kDegree)) << reason_of(cubic);
    Model quartic = plane();
    const Offset inner = square(quartic, shifted(quartic, 0));
    const Offset outer = square(quartic, inner);
    EXPECT_TRUE(names(with_root(quartic, outer), kDegree));
}

TEST(ScopeTest, OtherOperator)
{
    Model model = plane();
    const Offset x = leaf(model, 0);
    const Offset ratio = model.add_node(BIYOS_OP_DIV, std::array{x, leaf(model, 1)}, {});
    for (const Offset root : {sine(model, x), power(model, x, 3.0), power(model, x, 0.0), ratio})
    {
        const Model refused = with_root(model, root);
        EXPECT_TRUE(names(refused, "function 0")) << reason_of(refused);
        EXPECT_TRUE(names(refused, kOutside)) << reason_of(refused);
    }
}

TEST(ScopeTest, TwoFaults)
{
    Model model = plane();
    const Offset wave = sine(model, leaf(model, 0));
    const Offset quartic = square(model, square(model, leaf(model, 1)));
    const std::array roots{sine(model, quartic),
                           square(model, square(model, wave)),
                           product(model, {quartic, wave}),
                           difference(model, wave, quartic)};
    for (const Offset root : roots)
    {
        const Model refused = with_root(model, root);
        EXPECT_TRUE(names(refused, kOutside)) << reason_of(refused);
    }
}

TEST(ScopeTest, UnitPower)
{
    Model model = plane();
    const Offset squared = square(model, shifted(model, 0));
    for (const Offset same : unit_powers(model, shifted(model, 1)))
    {
        const Offset root = square(model, same);
        EXPECT_EQ(reason_of(with_root(model, root)), "");
    }
    for (const Offset same : unit_powers(model, squared))
    {
        const Offset fourth = square(model, same);
        EXPECT_EQ(reason_of(with_root(model, same)), "");
        EXPECT_TRUE(names(with_root(model, fourth), kDegree));
    }
    for (const Real limit : {-kInfinity, kInfinity})
    {
        const Offset neighbour = power(model, squared, std::nextafter(1.0, limit));
        EXPECT_TRUE(names(with_root(model, neighbour), kOutside));
    }
}

TEST(ScopeTest, UnusedFunction)
{
    Model model = plane();
    const Offset root = sine(model, leaf(model, 0));
    add_row(model, add_expression(model, root, {}), -kInfinity, kInfinity);
    EXPECT_EQ(reason_of(model), "");
}

TEST(ScopeTest, Kinds)
{
    EXPECT_EQ(reason_of(of_kind(VariableKind::Binary)), "");
    EXPECT_EQ(reason_of(of_kind(VariableKind::Integer)), "");
    EXPECT_TRUE(names(of_kind(VariableKind::SemiContinuous), "variable 2"));
    EXPECT_TRUE(names(of_kind(VariableKind::SemiContinuous), "semi-continuous"));
    EXPECT_TRUE(names(of_kind(VariableKind::SemiInteger), "semi-integer"));
}

TEST(ScopeTest, CrossedBounds)
{
    Model model = plane();
    model.add_variables(std::array{continuous(1.0, 0.0)});
    EXPECT_TRUE(names(model, "variable 2")) << reason_of(model);
    EXPECT_TRUE(names(model, "crossed bounds")) << reason_of(model);
}

TEST(ScopeTest, Callback)
{
    Model model = ruled();
    model.add_callback(std::array<Index, 1>{0}, nullptr);
    EXPECT_TRUE(names(model, "callbacks"));
}

TEST(ScopeTest, Cone)
{
    Model model = ruled();
    model.add_cones(std::array{ConeKind::Nonnegative},
                    kOne,
                    std::array<Index, 1>{0},
                    std::array<Offset, 2>{0, 0},
                    {});
    EXPECT_TRUE(names(model, "cones"));
}

TEST(ScopeTest, Complement)
{
    Model model = ruled();
    const Index multiplier = add_function(model, {{.variable = 1, .coefficient = 1.0}}, {});
    model.add_complements(std::array{
        Complement{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = multiplier}});
    EXPECT_TRUE(names(model, "complements"));
}

TEST(ScopeTest, OrderedSet)
{
    Model model = ruled();
    model.add_special_ordered_sets(std::array{SpecialOrderedSetKind::One},
                                   kOne,
                                   std::array{Member{0, 1.0}});
    EXPECT_TRUE(names(model, "special ordered sets"));
}

TEST(ScopeTest, Indicator)
{
    Model model = of_kind(VariableKind::Binary);
    add_function(model, {{.variable = 0, .coefficient = 1.0}}, {});
    model.add_indicators(std::array{
        Indicator{.variable = 2, .value = 1, .function = 0, .lower = 0.0, .upper = 1.0}});
    EXPECT_TRUE(names(model, "indicators"));
}
