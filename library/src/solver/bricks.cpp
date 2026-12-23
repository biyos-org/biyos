#include "solver/bricks.hpp"

#include "branch/bricks.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/pool.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/convergence/complementarity.hpp"
#include "core/stopping/convergence/feasibility.hpp"
#include "core/stopping/convergence/gap.hpp"
#include "core/stopping/convergence/stationarity.hpp"
#include "core/stopping/convergence/strong.hpp"
#include "core/stopping/detection/certificate.hpp"
#include "core/stopping/limit/deadline.hpp"
#include "core/stopping/limit/iterations.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/bricks.hpp"
#include "linalg/bricks.hpp"
#include "presolve/bricks.hpp"
#include "tree/bricks.hpp"

#include <memory>

namespace biyos::solver
{

namespace
{

using stopping::StoppingTest;

std::unique_ptr<StoppingTest> make_feasibility(const Lookup &lookup)
{
    return std::make_unique<stopping::Feasibility>(lookup);
}

std::unique_ptr<StoppingTest> make_stationarity(const Lookup &lookup)
{
    return std::make_unique<stopping::Stationarity>(lookup);
}

std::unique_ptr<StoppingTest> make_complementarity(const Lookup &lookup)
{
    return std::make_unique<stopping::Complementarity>(lookup);
}

std::unique_ptr<StoppingTest> make_gap_stationarity(const Lookup &lookup)
{
    return std::make_unique<stopping::GapStationarity>(lookup);
}

std::unique_ptr<StoppingTest> make_gap_complementarity(const Lookup &lookup)
{
    return std::make_unique<stopping::GapComplementarity>(lookup);
}

std::unique_ptr<StoppingTest> make_gap(const Lookup &lookup)
{
    return std::make_unique<stopping::Gap>(lookup);
}

std::unique_ptr<StoppingTest> make_restoration_stationarity(const Lookup &lookup)
{
    return std::make_unique<stopping::RestorationStationarity>(lookup);
}

std::unique_ptr<StoppingTest> make_strong(const Lookup &lookup)
{
    return std::make_unique<stopping::Strong>(lookup);
}

std::unique_ptr<StoppingTest> make_gap_strong(const Lookup &lookup)
{
    return std::make_unique<stopping::GapStrong>(lookup);
}

std::unique_ptr<StoppingTest> make_certificate(const Lookup &lookup)
{
    return std::make_unique<stopping::Certificate>(lookup);
}

std::unique_ptr<StoppingTest> make_iterations(const Lookup &lookup)
{
    return std::make_unique<stopping::Iterations>(lookup);
}

std::unique_ptr<StoppingTest> make_deadline(const Lookup &)
{
    return std::make_unique<stopping::Deadline>();
}

void add_stopping(Registry &registry)
{
    registry.add<StoppingTest>("feasibility", {}, make_feasibility);
    registry.add<StoppingTest>("stationarity", {}, make_stationarity);
    registry.add<StoppingTest>("complementarity", {}, make_complementarity);
    registry.add<StoppingTest>("gap_stationarity", {}, make_gap_stationarity);
    registry.add<StoppingTest>("gap_complementarity", {}, make_gap_complementarity);
    registry.add<StoppingTest>("gap", {}, make_gap);
    registry.add<StoppingTest>("restoration_stationarity", {}, make_restoration_stationarity);
    registry.add<StoppingTest>(stopping::kStrong, {}, make_strong);
    registry.add<StoppingTest>("gap_strong", {}, make_gap_strong);
    registry.add<StoppingTest>("certificate", {}, make_certificate);
    registry.add<StoppingTest>("iterations", {}, make_iterations);
    registry.add<StoppingTest>("deadline", {}, make_deadline);
}

}

void add_bricks(Registry &registry, Pool &pool)
{
    linalg::add_bricks(registry, pool);
    ipm::add_bricks(registry);
    presolve::add_bricks(registry);
    tree::add_bricks(registry);
    branch::add_bricks(registry);
    add_stopping(registry);
}

}
