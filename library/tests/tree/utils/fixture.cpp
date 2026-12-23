#include "fixture.hpp"

#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "solver/bricks.hpp"
#include "tree/domain.hpp"

#include <optional>
#include <utility>

namespace biyos::test
{

using tree::NodeSelector;
using tree::Result;

namespace
{

constexpr Band kUnitGap{.absolute = 1.0, .relative = 0.0};

}

SearchFixture::SearchFixture()
{
    solver::add_bricks(env_.registry(), env_.pool());
    allow(kUnitGap);
}

Result SearchFixture::searched(tree::Explorer &explorer, Index columns)
{
    const std::vector<Real> lower(to_size(columns), 0.0);
    const std::vector<Real> upper(to_size(columns), 10.0);
    return explored(explorer, tree::Box(lower, upper));
}

Result SearchFixture::explored(tree::Explorer &explorer, std::optional<tree::Box> box)
{
    const Lookup lookup(options_);
    const Deadline deadline(lookup, clock_, interrupt_);
    tree::Search search(env_.registry(), lookup, std::move(box));
    return search.run(explorer, deadline, Timing{env_.stream(), timings_});
}

Result SearchFixture::scripted(std::vector<Step> steps)
{
    Scripted explorer(std::move(steps));
    return searched(explorer, kColumns);
}

void SearchFixture::allow(Band gap)
{
    options_.set_double(Option::TreeGapAbs, gap.absolute);
    options_.set_double(Option::TreeGapRel, gap.relative);
}

void SearchFixture::choose(std::string_view name, Factory<NodeSelector> make)
{
    env_.registry().add_user<NodeSelector>(name, std::move(make));
    options_.set_string(Option::NodeSelect, name);
}

void expect(const Result &result, TerminationStatus status, Claim claim)
{
    EXPECT_EQ(result.report.status, status);
    EXPECT_EQ(result.report.claim, claim);
}

}
