#pragma once

#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/timing/clock.hpp"
#include "core/timing/interrupt.hpp"
#include "core/timing/timer.hpp"
#include "explorers.hpp"
#include "tree/domain.hpp"
#include "tree/search.hpp"
#include "tree/select/select.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string_view>
#include <vector>

namespace biyos::test
{

inline constexpr Index kColumns = 4;
inline constexpr Band kHalfGap{.absolute = 0.5, .relative = 0.0};

class SearchFixture : public testing::Test
{
  protected:
    SearchFixture();

    tree::Result searched(tree::Explorer &explorer, Index columns);
    tree::Result explored(tree::Explorer &explorer, std::optional<tree::Box> box);
    tree::Result scripted(std::vector<Step> steps);
    void allow(Band gap);
    void choose(std::string_view name, Factory<tree::NodeSelector> make);

    Env env_;
    Options options_{env_};
    FakeClock clock_;
    Interrupt interrupt_;
    TimingTree timings_;
};

void expect(const tree::Result &result, TerminationStatus status, Claim claim);

}
