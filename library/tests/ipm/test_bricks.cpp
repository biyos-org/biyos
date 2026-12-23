#include "core/env/env.hpp"
#include "core/options/lookup.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/globalize/filter.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/hessian/hessian.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/pairs/pairs.hpp"
#include "ipm/pairs/penalty.hpp"
#include "ipm/restore/feasibility.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/start/start.hpp"
#include "ipm/step/step.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Env;
using biyos::Lookup;
using biyos::ipm::Barrier;
using biyos::ipm::Correction;
using biyos::ipm::Feasibility;
using biyos::ipm::Filter;
using biyos::ipm::Globalization;
using biyos::ipm::Hessian;
using biyos::ipm::Inertial;
using biyos::ipm::Kkt;
using biyos::ipm::Pairing;
using biyos::ipm::Penalty;
using biyos::ipm::Restoration;
using biyos::ipm::Start;
using biyos::ipm::Step;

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
    EXPECT_NE(env.registry().make<Kkt>("normal", lookup), nullptr);
}

TEST_F(BrickTest, Correction)
{
    EXPECT_NE(env.registry().make<Correction>("fixed", lookup), nullptr);
    EXPECT_NE(env.registry().make<Correction>("inertia", lookup), nullptr);
}

TEST_F(BrickTest, DefaultCorrection)
{
    const auto correction = env.registry().select<Correction>(lookup);
    EXPECT_NE(dynamic_cast<Inertial *>(correction.get()), nullptr);
}

TEST_F(BrickTest, Globalization)
{
    EXPECT_NE(env.registry().make<Globalization>("filter", lookup), nullptr);
    EXPECT_NE(env.registry().make<Globalization>("none", lookup), nullptr);
}

TEST_F(BrickTest, DefaultGlobalization)
{
    const auto globalization = env.registry().select<Globalization>(lookup);
    EXPECT_NE(dynamic_cast<Filter *>(globalization.get()), nullptr);
}

TEST_F(BrickTest, Restoration)
{
    EXPECT_NE(env.registry().make<Restoration>("feasibility", lookup), nullptr);
    EXPECT_NE(env.registry().make<Restoration>("none", lookup), nullptr);
}

TEST_F(BrickTest, DefaultRestoration)
{
    const auto restoration = env.registry().select<Restoration>(lookup);
    EXPECT_NE(dynamic_cast<Feasibility *>(restoration.get()), nullptr);
}

TEST_F(BrickTest, Hessian)
{
    EXPECT_NE(env.registry().make<Hessian>("exact", lookup), nullptr);
}

TEST_F(BrickTest, Barrier)
{
    EXPECT_NE(env.registry().make<Barrier>("monotone", lookup), nullptr);
    EXPECT_NE(env.registry().make<Barrier>("probing", lookup), nullptr);
    EXPECT_NE(env.registry().make<Barrier>("quality", lookup), nullptr);
    EXPECT_NE(env.registry().make<Barrier>("centrality", lookup), nullptr);
}

TEST_F(BrickTest, Start)
{
    EXPECT_NE(env.registry().make<Start>("push", lookup), nullptr);
    EXPECT_NE(env.registry().make<Start>("lsq", lookup), nullptr);
}

TEST_F(BrickTest, Step)
{
    EXPECT_NE(env.registry().make<Step>("boundary", lookup), nullptr);
}

TEST_F(BrickTest, Pairing)
{
    EXPECT_NE(env.registry().make<Pairing>("penalty", lookup), nullptr);
}

TEST_F(BrickTest, DefaultPairing)
{
    const auto pairing = env.registry().select<Pairing>(lookup);
    EXPECT_NE(dynamic_cast<Penalty *>(pairing.get()), nullptr);
}

TEST_F(BrickTest, Selected)
{
    EXPECT_NE(env.registry().select<Kkt>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Correction>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Globalization>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Hessian>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Barrier>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Start>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Step>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Restoration>(lookup), nullptr);
    EXPECT_NE(env.registry().select<Pairing>(lookup), nullptr);
}
