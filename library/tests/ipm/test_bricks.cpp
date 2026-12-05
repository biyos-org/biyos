#include "core/env/env.hpp"
#include "core/options/lookup.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/kkt/kkt.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Env;
using biyos::Lookup;
using biyos::ipm::Correction;
using biyos::ipm::Kkt;

class BrickTest : public testing::Test
{
  protected:
    void SetUp() override { biyos::solver::add_bricks(env.registry(), env.pool()); }

    Env env;
    Lookup lookup{env.options()};
};

}

TEST_F(BrickTest, Kkt)
{
    EXPECT_NE(env.registry().make<Kkt>("augmented", lookup), nullptr);
}

TEST_F(BrickTest, Correction)
{
    EXPECT_NE(env.registry().make<Correction>("fixed", lookup), nullptr);
}

TEST_F(BrickTest, Selected)
{
    EXPECT_NE(env.registry().select<Kkt>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Correction>(lookup), nullptr);
}
