#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"

#include <gtest/gtest.h>

#include <array>
#include <vector>

namespace
{

using biyos::affine_functions;
using biyos::Complement;
using biyos::ConeKind;
using biyos::Constraint;
using biyos::covered_functions;
using biyos::Index;
using biyos::linear;
using biyos::LinearTerm;
using biyos::Member;
using biyos::Model;
using biyos::Offset;
using biyos::quadratic_functions;
using biyos::Real;
using biyos::SpecialOrderedSetKind;
using biyos::Variable;
using biyos::VariableKind;
using biyos::widest;

Model program()
{
    Model model;
    model.add_variables(std::vector<Variable>(2, widest(VariableKind::Continuous)));
    const std::vector<Offset> starts{0, 2, 4};
    const std::vector<LinearTerm> terms{{0, 1.0}, {1, 2.0}, {0, 1.0}, {1, -1.0}};
    model.add_functions(std::vector<Real>(2, 0.0), starts, terms);
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 0.0, .upper = 1.0}});
    return model;
}

TEST(AffineTest, Program)
{
    EXPECT_EQ(affine_functions(program()), (std::vector<bool>{true, true}));
}

TEST(AffineTest, Quadratic)
{
    Model model = program();
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 1, .coefficient = 1.0}});
    EXPECT_EQ(affine_functions(model), (std::vector<bool>{true, false}));
    EXPECT_EQ(quadratic_functions(model), (std::vector<bool>{true, true}));
}

TEST(AffineTest, Expression)
{
    Model model = program();
    const std::array child{model.add_variable_node(0)};
    const std::array root{model.add_node(BIYOS_OP_EXP, child, {})};
    model.attach_expressions(std::array<Index, 1>{0}, root);
    EXPECT_EQ(affine_functions(model), (std::vector<bool>{false, true}));
    EXPECT_EQ(quadratic_functions(model), (std::vector<bool>{false, true}));
}

TEST(AffineTest, Callback)
{
    Model model = program();
    model.add_callback(std::array<Index, 1>{1}, nullptr);
    EXPECT_EQ(affine_functions(model), (std::vector<bool>{true, false}));
    EXPECT_EQ(covered_functions(model), (std::vector<bool>{false, true}));
    EXPECT_EQ(quadratic_functions(model), (std::vector<bool>{true, false}));
    EXPECT_EQ(covered_functions(program()), (std::vector<bool>{false, false}));
}

TEST(LinearTest, Program)
{
    EXPECT_TRUE(linear(program()));
}

TEST(LinearTest, Empty)
{
    EXPECT_TRUE(linear(Model{}));
}

TEST(LinearTest, Quadratic)
{
    Model model = program();
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 0, .column = 0, .coefficient = 1.0}});
    EXPECT_FALSE(linear(model));
}

TEST(LinearTest, Expression)
{
    Model model = program();
    const std::array child{model.add_variable_node(0)};
    const std::array root{model.add_node(BIYOS_OP_EXP, child, {})};
    model.attach_expressions(std::array<Index, 1>{1}, root);
    EXPECT_FALSE(linear(model));
}

TEST(LinearTest, Discrete)
{
    for (const VariableKind kind : {VariableKind::Binary,
                                    VariableKind::Integer,
                                    VariableKind::SemiContinuous,
                                    VariableKind::SemiInteger})
    {
        Model model = program();
        model.add_variables(std::array{widest(kind)});
        EXPECT_FALSE(linear(model)) << static_cast<int>(kind);
    }
}

TEST(LinearTest, Callback)
{
    Model model = program();
    model.add_callback(std::array<Index, 1>{1}, nullptr);
    EXPECT_FALSE(linear(model));
}

TEST(LinearTest, Cone)
{
    Model model = program();
    model.add_cones(std::array{ConeKind::SecondOrder},
                    std::array<Offset, 2>{0, 2},
                    std::array<Index, 2>{0, 1},
                    std::array<Offset, 2>{0, 0},
                    {});
    EXPECT_FALSE(linear(model));
}

TEST(LinearTest, Complement)
{
    Model model = program();
    model.add_complements(
        std::array{Complement{.function = 1, .lower = 0.0, .upper = 1.0, .multiplier = 0}});
    EXPECT_FALSE(linear(model));
}

TEST(LinearTest, Ordered)
{
    Model model = program();
    model.add_special_ordered_sets(
        std::array{SpecialOrderedSetKind::One},
        std::array<Offset, 2>{0, 2},
        std::array{Member{.variable = 0, .weight = 1.0}, Member{.variable = 1, .weight = 2.0}});
    EXPECT_FALSE(linear(model));
}

}
