#include "core/numbers.hpp"
#include "model/model.hpp"

#include <gtest/gtest.h>

#include <functional>
#include <limits>
#include <vector>

namespace
{

using biyos::Complement;
using biyos::Constraint;
using biyos::Index;
using biyos::Model;
using biyos::NlFile;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::VariableKind;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr Variable kFree{.kind = VariableKind::Continuous, .lower = -kInfinity, .upper = kInfinity};
constexpr Constraint kRow{.function = 0, .lower = 0.0, .upper = 1.0};
constexpr Complement kPair{.function = 0, .lower = 0.0, .upper = kInfinity, .multiplier = 1};

Model read_like()
{
    Model model;
    model.add_variables(std::vector{kFree, kFree});
    model.add_functions(std::vector{0.0, 0.0}, std::vector<Offset>{0, 0, 0}, {});
    model.add_constraints(std::vector{kRow, kRow});
    model.add_complements(std::vector{kPair});
    model.set_nl_file({.rows = {0, 1}, .columns = {0, 1}, .options = {1, 1, 0}, .vbtol = {}});
    return model;
}

bool kept(const std::function<void(Model &)> &edit)
{
    Model model = read_like();
    edit(model);
    return model.nl_file() != nullptr;
}

}

TEST(NlFileTest, Kept)
{
    Model model = read_like();
    const Index first = 0;
    const Constraint wider{.function = 1, .lower = -1.0, .upper = 2.0};
    model.set_constraints(std::vector{first}, std::vector{wider});
    model.set_name("kept");
    const Model copy = model;
    ASSERT_NE(copy.nl_file(), nullptr);
    EXPECT_EQ(copy.nl_file()->rows, (std::vector<Index>{0, 1}));
    EXPECT_EQ(copy.nl_file()->columns, (std::vector<Index>{0, 1}));
    EXPECT_EQ(copy.nl_file()->options, (std::vector<Offset>{1, 1, 0}));
    EXPECT_FALSE(copy.nl_file()->vbtol.has_value());
}

TEST(NlFileTest, Absent)
{
    EXPECT_EQ(Model().nl_file(), nullptr);
}

TEST(NlFileTest, Dropped)
{
    EXPECT_FALSE(kept([](Model &model) { model.add_variables(std::vector{kFree}); }));
    EXPECT_FALSE(kept([](Model &model) { model.delete_variables(std::vector<Index>{1}); }));
    EXPECT_FALSE(kept([](Model &model) { model.add_constraints(std::vector{kRow}); }));
    EXPECT_FALSE(kept([](Model &model) { model.delete_constraints(std::vector<Index>{0}); }));
    EXPECT_FALSE(kept([](Model &model) { model.add_complements(std::vector{kPair}); }));
    EXPECT_FALSE(kept([](Model &model) { model.delete_complements(std::vector<Index>{0}); }));
}

TEST(NlFileTest, Unchanged)
{
    EXPECT_TRUE(kept([](Model &model) { model.add_variables({}); }));
    EXPECT_TRUE(kept([](Model &model) { model.delete_variables({}); }));
    EXPECT_TRUE(kept([](Model &model) { model.add_constraints({}); }));
    EXPECT_TRUE(kept([](Model &model) { model.delete_constraints({}); }));
    EXPECT_TRUE(kept([](Model &model) { model.add_complements({}); }));
    EXPECT_TRUE(kept([](Model &model) { model.delete_complements({}); }));
}
