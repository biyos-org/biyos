#include "linalg/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/factor/lapack.hpp"
#include "linalg/kernel/blas.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/order/natural.hpp"
#include "linalg/order/order.hpp"
#include "linalg/refine/classic.hpp"
#include "linalg/refine/none.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/scale/none.hpp"
#include "linalg/scale/ruiz.hpp"
#include "linalg/scale/scale.hpp"

#include <array>
#include <memory>

namespace biyos::linalg
{

namespace
{

std::unique_ptr<Ordering> make_natural(const Lookup &)
{
    return std::make_unique<Natural>();
}

std::unique_ptr<Ordering> make_amd(const Lookup &)
{
    return std::make_unique<Amd>();
}

std::unique_ptr<Scaling> make_unscaled(const Lookup &)
{
    return std::make_unique<Unscaled>();
}

std::unique_ptr<Scaling> make_ruiz(const Lookup &lookup)
{
    const int sweeps = lookup.get_int(Option::ScaleRuizSweeps);
    const Real tolerance = Tolerances(lookup).threshold<Option::ScaleRuizTol>();
    return std::make_unique<Ruiz>(sweeps, tolerance);
}

std::unique_ptr<LinearSolver> make_lapack(const Lookup &)
{
    return std::make_unique<Lapack>();
}

std::unique_ptr<Kernel> make_native(const Lookup &)
{
    return std::make_unique<Native>();
}

std::unique_ptr<Kernel> make_blas(const Lookup &)
{
    return std::make_unique<Blas>(std::make_unique<Native>());
}

std::unique_ptr<Refining> make_unrefined(const Lookup &)
{
    return std::make_unique<Unrefined>();
}

std::unique_ptr<Refining> make_classic(const Lookup &)
{
    return std::make_unique<Classic>();
}

constexpr std::array kRuizOptions{Option::ScaleRuizSweeps, Option::ScaleRuizTol};

}

void add_bricks(Registry &registry)
{
    registry.add<Ordering>("natural", {}, make_natural);
    registry.add<Ordering>("amd", {}, make_amd);
    registry.add<Scaling>("none", {}, make_unscaled);
    registry.add<Scaling>("ruiz", kRuizOptions, make_ruiz);
    registry.add<LinearSolver>("lapack", {}, make_lapack);
    registry.add<Kernel>("native", {}, make_native);
    registry.add<Kernel>("blas", {}, make_blas);
    registry.add<Refining>("none", {}, make_unrefined);
    registry.add<Refining>("classic", {}, make_classic);
}

}
