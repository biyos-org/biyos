#include "tree/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/optgap.hpp"
#include "core/stopping/limit/nodes.hpp"
#include "core/stopping/stopping.hpp"
#include "tree/select/best.hpp"
#include "tree/select/dive.hpp"
#include "tree/select/select.hpp"

#include <memory>

namespace biyos::tree
{

namespace
{

using stopping::StoppingTest;

std::unique_ptr<NodeSelector> make_best(const Lookup &)
{
    return std::make_unique<Best>();
}

std::unique_ptr<NodeSelector> make_dive(const Lookup &)
{
    return std::make_unique<Dive>(std::make_unique<Best>());
}

std::unique_ptr<StoppingTest> make_optgap(const Lookup &lookup)
{
    return std::make_unique<stopping::OptimalityGap>(lookup);
}

std::unique_ptr<StoppingTest> make_nodes(const Lookup &lookup)
{
    return std::make_unique<stopping::NodeLimit>(lookup);
}

}

void add_bricks(Registry &registry)
{
    registry.add<NodeSelector>("best", {}, make_best);
    registry.add<NodeSelector>("dive", {}, make_dive);
    registry.add<StoppingTest>(stopping::kOptimalityGap, {}, make_optgap);
    registry.add<StoppingTest>(stopping::kNodes, {}, make_nodes);
}

}
