#include "linalg/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/factor/lapack.hpp"
#include "linalg/factor/multifrontal.hpp"
#include "linalg/kernel/blas.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/order/amd.hpp"
#include "linalg/order/matched.hpp"
#include "linalg/order/natural.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/refine/classic.hpp"
#include "linalg/refine/none.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/scale/none.hpp"
#include "linalg/scale/ruiz.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/shelves/shelves.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/symbolic/analyse.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>

namespace biyos::linalg
{

namespace
{

std::size_t threads_of(const Pool &pool, const Lookup &lookup)
{
    return pool.capped(to_size(lookup.options().get_int(Option::Threads)));
}

std::unique_ptr<Ordering> make_natural(const Lookup &)
{
    return std::make_unique<Natural>();
}

std::unique_ptr<Ordering> make_amd(const Lookup &)
{
    return std::make_unique<Amd>();
}

std::unique_ptr<Ordering> make_matched(const Lookup &)
{
    return std::make_unique<Matched>();
}

std::unique_ptr<Scaling> make_unscaled(const Lookup &)
{
    return std::make_unique<Unscaled>();
}

std::unique_ptr<Scaling> make_ruiz(Pool &pool, const Lookup &lookup)
{
    const int sweeps = lookup.get_int(Option::ScaleRuizSweeps);
    const Real tolerance = Tolerances(lookup).threshold<Option::ScaleRuizTol>();
    return std::make_unique<Ruiz>(sweeps, tolerance, Norms(pool, threads_of(pool, lookup)));
}

std::unique_ptr<LinearSolver> make_lapack(const Registry &registry, const Lookup &lookup)
{
    const Real small = Tolerances(lookup).threshold<Option::PivotThresholdSmall>();
    return std::make_unique<Lapack>(registry.select<Scaling>(lookup), small);
}

std::unique_ptr<LinearSolver> make_multifrontal(const Registry &registry,
                                                Pool &pool,
                                                const Lookup &lookup)
{
    Multifrontal::Bricks bricks{.scaling = registry.select<Scaling>(lookup),
                                .ordering = registry.select<Ordering>(lookup),
                                .pivoting = std::make_unique<Threshold>(),
                                .kernel = registry.select<Kernel>(lookup)};
    const Pivoting::Settings settings = settings_of(Tolerances(lookup));
    const Threads threads{.pool = pool,
                          .count = threads_of(pool, lookup),
                          .grain = numeric::kGrain};
    return std::make_unique<Multifrontal>(std::move(bricks),
                                          settings,
                                          symbolic::Settings{},
                                          threads,
                                          lookup.get_int(Option::Seed));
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
constexpr std::array kPivotOptions{Option::PivotThresholdU, Option::Seed};

}

void add_bricks(Registry &registry, Pool &pool)
{
    registry.add<Ordering>("natural", {}, make_natural);
    registry.add<Ordering>("amd", {}, make_amd);
    registry.add<Ordering>("matched", {}, make_matched);
    registry.add<Scaling>("none", {}, make_unscaled);
    registry.add<Scaling>("ruiz", kRuizOptions, std::bind_front(make_ruiz, std::ref(pool)));
    registry.add<LinearSolver>("lapack", {}, std::bind_front(make_lapack, std::cref(registry)));
    registry.add<LinearSolver>(
        "multifrontal",
        kPivotOptions,
        std::bind_front(make_multifrontal, std::cref(registry), std::ref(pool)));
    registry.add<Kernel>("native", {}, make_native);
    registry.add<Kernel>("blas", {}, make_blas);
    registry.add<Refining>("none", {}, make_unrefined);
    registry.add<Refining>("classic", {}, make_classic);
}

}
