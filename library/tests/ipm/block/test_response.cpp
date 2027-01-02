#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/response.hpp"
#include "ipm/form/form.hpp"
#include "pair.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::ipm::Response;
using biyos::test::Bound;
using biyos::test::Pair;
using biyos::test::Quadratic;

using Reals = std::vector<Real>;

constexpr Real kMu = 0.1;

Quadratic boxed()
{
    const std::vector<Bound> variables{{.lower = 0.0, .upper = 1.0}};
    return {{.linear = {0.0}, .quadratic = {}}, variables, {}};
}

void expect_equal(const Reals &found, const Reals &expected)
{
    ASSERT_EQ(found.size(), expected.size());
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_DOUBLE_EQ(found[i], expected[i]) << i;
    }
}

class ResponseTest : public testing::Test
{
  protected:
    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = boxed();
    Form form = Form::build(problem, Lookup(options), timing);
};

}

TEST_F(ResponseTest, Orthant)
{
    const Blocks blocks(form);
    Response response(blocks);
    Reals dw(2);
    response.dual(Reals{0.5, 2.0}, Reals{2.0, 0.25}, Reals{0.1, -0.1}, kMu, dw);
    expect_equal(dw, {-2.2, -0.1875});
}

TEST_F(ResponseTest, Pair)
{
    Blocks blocks(form);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 0}, Reals{1.0, 1.0}));
    Response response(blocks);
    Reals dw(4);
    response.dual(Reals{0.5, 2.0, 3.0, 1.0},
                  Reals{2.0, 0.25, 1.0, 2.0},
                  Reals{0.1, -0.1, 1.0, -1.0},
                  kMu,
                  dw);
    expect_equal(dw, {-2.2, -0.1875, -2.4, -1.8});
}

TEST_F(ResponseTest, Bend)
{
    Blocks blocks(form);
    blocks.add(std::make_unique<Pair>(std::vector<Index>{0, 0}, Reals{1.0, 1.0}));
    Response response(blocks);
    const Reals u{0.5, 2.0, 3.0, 1.0};
    const Reals w{2.0, 0.25, 1.0, 2.0};
    const Reals du{0.1, -0.1, 1.0, -1.0};
    const Reals none(4);
    Reals held(4);
    Reals moved(4);
    response.dual(u, w, none, kMu, held);
    response.dual(u, w, du, kMu, moved);
    Real expected = 0.0;
    for (std::size_t i = 0; i < du.size(); ++i)
    {
        expected += du[i] * (held[i] - moved[i]);
    }
    EXPECT_DOUBLE_EQ(response.bend(u, w, du), expected);
    EXPECT_GT(expected, 0.0);
}
