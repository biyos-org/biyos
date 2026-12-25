#include "boxes.hpp"
#include "builders.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "exact.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "fixture.hpp"
#include "forms.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"
#include "random.hpp"
#include "relax/extended/build.hpp"
#include "relax/extended/layout.hpp"
#include "relax/extended/relaxation.hpp"
#include "samples.hpp"
#include "values.hpp"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <string>
#include <vector>

namespace
{

using biyos::Band;
using biyos::bounded;
using biyos::Constraint;
using biyos::difference;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Family;
using biyos::Index;
using biyos::Interval;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::to_index;
using biyos::to_offset;
using biyos::Tolerances;
using biyos::Variable;
using biyos::relax::Block;
using biyos::relax::block_of;
using biyos::relax::Layout;
using biyos::relax::layout_of;
using biyos::relax::model_of;
using biyos::relax::Relaxation;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_row;
using biyos::test::Box;
using biyos::test::continuous;
using biyos::test::draw_box;
using biyos::test::draw_from;
using biyos::test::draw_model;
using biyos::test::draw_part;
using biyos::test::Engine;
using biyos::test::Exact;
using biyos::test::holds;
using biyos::test::kCross;
using biyos::test::kSquare;
using biyos::test::lifted;
using biyos::test::plane;
using biyos::test::Point;
using biyos::test::satisfied;
using biyos::test::shifted;
using biyos::test::SolverFixture;
using biyos::test::square;
using biyos::test::Terms;
using biyos::test::terms_of;
using biyos::test::value_of;
using biyos::test::within;

constexpr unsigned kSeed = 1711;
constexpr int kModels = 300;
constexpr int kBoxes = 6;
constexpr int kPoints = 6;
constexpr int kDraws = 2000;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

constexpr const char *kBadSize = "box: not one bound per variable";
constexpr const char *kNoValue = "variable 1: the box holds no value";

Box box_of(const Model &user)
{
    Box box;
    for (const Variable &variable : user.variables(0, user.n_variables()))
    {
        box.emplace_back(variable.lower, variable.upper);
    }
    return box;
}

bool tolerated(const Model &model, Index row, const Point &point, const Tolerances &tolerances)
{
    const auto [function, lower, upper] = model.constraint(row);
    const Band band = band_of(model.tolerance_of(Family::Constraint, row));
    const Tolerances::Range accepted = tolerances.accepted(lower, upper, band);
    return within(value_of(model, function, point), accepted.lower, accepted.upper);
}

bool holds(const Relaxation &relaxation, const std::vector<Real> &x)
{
    const Layout &layout = relaxation.layout();
    return holds(relaxation.model(), to_index(layout.rows.size()), lifted(layout.columns, x));
}

Model missed(const Box &box, Real value, Real step)
{
    Model user;
    for (const Interval side : box)
    {
        user.add_variables(std::array{continuous(side.lower(), side.upper())});
    }
    const Index function = add_function(user, {}, kCross);
    add_row(user, function, -kInfinity, value - step);
    add_row(user, function, value + step, kInfinity);
    add_row(user, function, value + step, value + step);
    return user;
}

void vacate(Model &model, Index row)
{
    const Offset start = to_offset(model.linear_terms(0, row).size());
    const Offset result = to_offset(model.linear_terms(0, row + 1).size()) - 1;
    for (Offset term = start; term < result; ++term)
    {
        model.set_linear_coefficients(std::array{term}, std::array{0.0});
    }
    if (start < result)
    {
        const Constraint free{.function = row, .lower = -kInfinity, .upper = kInfinity};
        model.set_constraints(std::array{row}, std::array{free});
    }
}

Model vacated(const Relaxation &relaxation, const Model &built)
{
    Model model = relaxation.model();
    for (const auto &product : relaxation.layout().products)
    {
        for (Index k = 0; k < rows_of(product); ++k)
        {
            vacate(model, product.first + k);
        }
    }
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        model.set_variables(std::array{j}, std::array{built.variable(j)});
    }
    return model;
}

std::vector<bool> present(const Relaxation &relaxation)
{
    const Block block = block_of(relaxation.layout().products.front());
    std::vector<bool> rows;
    for (const Index row : {block.below[0], block.below[1], block.above[0], block.above[1]})
    {
        const auto [function, lower, upper] = relaxation.model().constraint(row);
        rows.push_back(bounded(lower) || bounded(upper));
    }
    return rows;
}

Terms row_of(const Model &model, Index row)
{
    return terms_of(model.linear_terms(row, row + 1));
}

template <typename Action> std::string reason_of(Action action)
{
    try
    {
        action();
    }
    catch (const Error &error)
    {
        EXPECT_EQ(error.kind(), ErrorKind::InvalidArgument);
        return error.object() + ": " + error.message();
    }
    return "";
}

class UpdateTest : public SolverFixture
{
  protected:
    Relaxation relaxed(const Model &user) { return {user, layout_of(user, solver(), timing())}; }

    void update(Relaxation &relaxation, const Box &box)
    {
        std::vector<Real> lower;
        std::vector<Real> upper;
        for (const Interval side : box)
        {
            lower.push_back(side.lower());
            upper.push_back(side.upper());
        }
        relaxation.update(lower, upper, timing());
    }

    Relaxation crossed()
    {
        Model user = plane();
        add_row(user, add_function(user, {}, kCross), 0.5, 0.5);
        return relaxed(user);
    }
};

}

TEST_F(UpdateTest, PointsHeld)
{
    Engine engine(kSeed);
    for (int k = 0; k < kModels; ++k)
    {
        const Model user = draw_model(engine);
        Relaxation relaxation = relaxed(user);
        Box box = box_of(user);
        for (int step = 0; step < kBoxes; ++step)
        {
            for (int draw = 0; draw < kPoints; ++draw)
            {
                EXPECT_TRUE(holds(relaxation, draw_from(box, engine)));
            }
            box = draw_part(box_of(user), engine);
            update(relaxation, box);
        }
    }
}

TEST_F(UpdateTest, PatternKept)
{
    Engine engine(kSeed);
    for (int k = 0; k < kModels; ++k)
    {
        const Model user = draw_model(engine);
        Relaxation relaxation = relaxed(user);
        const Model first = relaxation.model();
        const Model built = model_of(user, relaxation.layout());
        for (int step = 0; step < kBoxes; ++step)
        {
            update(relaxation, draw_part(box_of(user), engine));
            EXPECT_EQ(difference(vacated(relaxation, built), built), "");
        }
        update(relaxation, box_of(user));
        EXPECT_EQ(difference(relaxation.model(), first), "");
    }
}

TEST_F(UpdateTest, ProductRows)
{
    Relaxation relaxation = crossed();
    update(relaxation, {{0.0, 2.0}, {1.0, 3.0}});
    const Model &model = relaxation.model();
    const Block block = block_of(relaxation.layout().products.front());
    EXPECT_EQ(row_of(model, block.below[0]), (Terms{{0, -1.0}, {1, 0.0}, {2, 1.0}}));
    EXPECT_EQ(row_of(model, block.below[1]), (Terms{{0, -3.0}, {1, -2.0}, {2, 1.0}}));
    EXPECT_EQ(row_of(model, block.above[0]), (Terms{{0, -1.0}, {1, -2.0}, {2, 1.0}}));
    EXPECT_EQ(row_of(model, block.above[1]), (Terms{{0, -3.0}, {1, 0.0}, {2, 1.0}}));
    EXPECT_DOUBLE_EQ(model.constraint(block.below[0]).lower, 0.0);
    EXPECT_DOUBLE_EQ(model.constraint(block.below[1]).lower, -6.0);
    EXPECT_DOUBLE_EQ(model.constraint(block.above[0]).upper, -2.0);
    EXPECT_DOUBLE_EQ(model.constraint(block.above[1]).upper, 0.0);
    EXPECT_DOUBLE_EQ(model.variable(2).lower, 0.0);
    EXPECT_DOUBLE_EQ(model.variable(2).upper, 6.0);
}

TEST_F(UpdateTest, SquareRows)
{
    Model user = plane();
    add_row(user, add_function(user, {}, kSquare), 0.5, 0.5);
    Relaxation relaxation = relaxed(user);
    update(relaxation, {{-1.0, 2.0}, {-1.0, 1.0}});
    const Model &model = relaxation.model();
    const Block block = block_of(relaxation.layout().products.front());
    EXPECT_EQ(row_of(model, block.curve), (Terms{{2, -1.0}}));
    EXPECT_EQ(model.constraint(block.curve).upper, 0.0);
    EXPECT_EQ(row_of(model, block.secant), (Terms{{0, -1.0}, {2, 1.0}}));
    EXPECT_DOUBLE_EQ(model.constraint(block.secant).upper, 2.0);
    EXPECT_DOUBLE_EQ(model.variable(2).lower, 0.0);
    EXPECT_DOUBLE_EQ(model.variable(2).upper, 4.0);
}

TEST_F(UpdateTest, FormBox)
{
    Model user = plane();
    add_row(user, add_expression(user, square(user, shifted(user, 0)), {}), -kInfinity, 3.0);
    Relaxation relaxation = relaxed(user);
    update(relaxation, {{0.0, 1.0}, {-1.0, 1.0}});
    EXPECT_DOUBLE_EQ(relaxation.model().variable(2).lower, 1.0);
    EXPECT_DOUBLE_EQ(relaxation.model().variable(2).upper, 2.0);
    EXPECT_DOUBLE_EQ(relaxation.model().variable(3).lower, 1.0);
    EXPECT_DOUBLE_EQ(relaxation.model().variable(3).upper, 4.0);
}

TEST_F(UpdateTest, PinnedFactor)
{
    Relaxation relaxation = crossed();
    update(relaxation, {{2.0, 2.0}, {1.0, 3.0}});
    const auto held = [&](Real result)
    { return holds(relaxation.model(), 1, Point{Exact(2.0), Exact(2.5), Exact(result)}); };
    EXPECT_TRUE(held(5.0));
    EXPECT_FALSE(held(5.0 - 1e-9));
    EXPECT_FALSE(held(5.0 + 1e-9));
}

TEST_F(UpdateTest, PinnedRows)
{
    struct Other
    {
        Interval box;
        Real tangent;
    };
    Relaxation relaxation = crossed();
    const Model &model = relaxation.model();
    const Model before = model;
    const Block block = block_of(relaxation.layout().products.front());
    const Interval wide(-1.0, 1.0);
    const std::vector<Other> others{
        {.box = Interval::entire(), .tangent = 0.0},
        {.box = {-1e9, 1e9}, .tangent = 0.0},
        {.box = wide, .tangent = 1.0},
    };
    for (const Real value : {2.0, 0.0, -0.5})
    {
        const auto held = [&](Real y, Real result)
        { return holds(model, 1, Point{Exact(value), Exact(y), Exact(result)}); };
        for (const auto &[box, tangent] : others)
        {
            update(relaxation, {Interval::point(value), box});
            EXPECT_EQ(present(relaxation), (std::vector<bool>{true, false, true, false}));
            for (const Index row : {block.below[0], block.above[0]})
            {
                EXPECT_EQ(row_of(model, row), (Terms{{0, -tangent}, {1, -value}, {2, 1.0}}));
            }
            for (const Real y : {-1.0, 0.25, 1.0})
            {
                EXPECT_TRUE(held(y, value * y));
                EXPECT_FALSE(held(y, value * y - 1e-9));
                EXPECT_FALSE(held(y, value * y + 1e-9));
            }
            update(relaxation, {wide, wide});
            EXPECT_EQ(difference(model, before), "");
        }
    }
}

TEST_F(UpdateTest, InfiniteFactor)
{
    Relaxation relaxation = crossed();
    const Model &model = relaxation.model();
    const Interval x(-1.0, 1.0);
    const std::vector<bool> all(4, true);
    const Block block = block_of(relaxation.layout().products.front());
    EXPECT_EQ(present(relaxation), all);
    update(relaxation, {x, {0.0, kInfinity}});
    EXPECT_EQ(present(relaxation), (std::vector<bool>{true, false, true, false}));
    EXPECT_EQ(row_of(model, block.below[1]), (Terms{{0, 0.0}, {1, 0.0}, {2, 1.0}}));
    EXPECT_EQ(model.variable(2).upper, kInfinity);
    update(relaxation, {x, x});
    EXPECT_EQ(present(relaxation), all);
    update(relaxation, {x, Interval::entire()});
    EXPECT_EQ(present(relaxation), std::vector<bool>(4, false));
    EXPECT_EQ(model.variable(2).lower, -kInfinity);
}

TEST_F(UpdateTest, ExtremeFactors)
{
    Relaxation relaxation = crossed();
    const Variable &result = relaxation.model().variable(2);
    update(relaxation, {Interval::point(1e200), Interval::point(1e200)});
    EXPECT_TRUE(bounded(result.lower));
    EXPECT_EQ(result.upper, kInfinity);
    EXPECT_EQ(present(relaxation), std::vector<bool>(4, false));
    update(relaxation, {Interval::point(1e-200), Interval::point(1e-200)});
    EXPECT_LE(result.lower, 0.0);
    EXPECT_GT(result.upper, 0.0);
}

TEST_F(UpdateTest, BandKept)
{
    const Tolerances tolerances(lookup_);
    Engine engine(kSeed);
    for (int k = 0; k < kDraws; ++k)
    {
        const Box box{draw_box(engine), draw_box(engine)};
        const std::vector<Real> x = draw_from(box, engine);
        const Real value = x[0] * x[1];
        const Real step = 0.5 * tolerances.allowance(value, {});
        const Relaxation relaxation = relaxed(missed(box, value, step));
        const Point point = lifted(relaxation.layout().columns, x);
        for (Index row = 0; row < 3; ++row)
        {
            EXPECT_FALSE(satisfied(relaxation.model(), row, point));
            EXPECT_TRUE(tolerated(relaxation.model(), row, point, tolerances));
        }
        EXPECT_TRUE(holds(relaxation.model(), 3, point));
    }
}

TEST_F(UpdateTest, NoProduct)
{
    Model user = plane();
    add_row(user, add_function(user, {{.variable = 1, .coefficient = 2.0}}, {}), -1.0, 3.0);
    Relaxation relaxation = relaxed(user);
    update(relaxation, {{0.0, 1.0}, {0.0, kInfinity}});
    EXPECT_EQ(relaxation.model().variable(0).lower, 0.0);
    EXPECT_EQ(relaxation.model().variable(1).upper, kInfinity);
    Relaxation empty = relaxed(Model());
    update(empty, {});
    EXPECT_EQ(empty.model().n_variables(), 0);
}

TEST_F(UpdateTest, BadBox)
{
    Relaxation relaxation = crossed();
    const Model before = relaxation.model();
    const auto reason = [&](const std::vector<Real> &lower, const std::vector<Real> &upper)
    { return reason_of([&] { relaxation.update(lower, upper, timing()); }); };
    const std::vector<Real> zeros(2, 0.0);
    EXPECT_EQ(reason({}, zeros), kBadSize);
    EXPECT_EQ(reason(zeros, {0.0}), kBadSize);
    EXPECT_EQ(reason(zeros, {0.0, 0.0, 0.0}), kBadSize);
    EXPECT_EQ(reason({0.0, 1.0}, zeros), kNoValue);
    EXPECT_EQ(reason({0.0, kNan}, zeros), kNoValue);
    EXPECT_EQ(reason(zeros, {0.0, kNan}), kNoValue);
    EXPECT_EQ(reason({0.0, kInfinity}, {0.0, kInfinity}), kNoValue);
    EXPECT_EQ(reason({0.0, -kInfinity}, {0.0, -kInfinity}), kNoValue);
    EXPECT_EQ(difference(relaxation.model(), before), "");
}
