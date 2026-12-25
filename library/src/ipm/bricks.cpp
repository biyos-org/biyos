#include "ipm/bricks.hpp"

#include "core/bricks/registry.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/barrier/centrality.hpp"
#include "ipm/barrier/monotone.hpp"
#include "ipm/barrier/probing.hpp"
#include "ipm/barrier/quality.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/fixed.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/globalize/filter.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/globalize/unguarded.hpp"
#include "ipm/hessian/exact.hpp"
#include "ipm/hessian/hessian.hpp"
#include "ipm/kkt/augmented.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/kkt/normal.hpp"
#include "ipm/newton/border.hpp"
#include "ipm/pairs/pairs.hpp"
#include "ipm/pairs/penalty.hpp"
#include "ipm/restore/feasibility.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/restore/unrestored.hpp"
#include "ipm/start/lsq.hpp"
#include "ipm/start/push.hpp"
#include "ipm/start/start.hpp"
#include "ipm/step/boundary.hpp"
#include "ipm/step/step.hpp"
#include "linalg/refine/refine.hpp"

#include <array>
#include <functional>
#include <memory>

namespace biyos::ipm
{

namespace
{

std::unique_ptr<Kkt> make_augmented(const Registry &registry, const Lookup &lookup)
{
    return std::make_unique<Augmented>(registry.select<linalg::Refining>(lookup),
                                       linalg::settings_of(lookup),
                                       Tolerances(lookup));
}

std::unique_ptr<Kkt> make_normal(const Registry &registry, const Lookup &lookup)
{
    return std::make_unique<Normal>(registry.select<linalg::Refining>(lookup),
                                    linalg::settings_of(lookup),
                                    Tolerances(lookup),
                                    newton::threshold_of(lookup));
}

std::unique_ptr<Correction> make_fixed(const Lookup &)
{
    return std::make_unique<Fixed>();
}

std::unique_ptr<Correction> make_inertia(const Lookup &)
{
    return std::make_unique<Inertial>();
}

std::unique_ptr<Globalization> make_filter(const Lookup &)
{
    return std::make_unique<Filter>();
}

std::unique_ptr<Globalization> make_none(const Lookup &)
{
    return std::make_unique<Unguarded>();
}

std::unique_ptr<Restoration> make_feasibility(const Lookup &)
{
    return std::make_unique<Feasibility>();
}

std::unique_ptr<Restoration> make_unrestored(const Lookup &)
{
    return std::make_unique<Unrestored>();
}

std::unique_ptr<Hessian> make_exact(const Lookup &)
{
    return std::make_unique<Exact>();
}

std::unique_ptr<Barrier> make_monotone(const Lookup &)
{
    return std::make_unique<Monotone>();
}

Adaptive::Settings adaptive_settings(const Lookup &lookup)
{
    return {
        .lowest = lookup.get_double(Option::BarrierLowest),
        .highest = lookup.get_double(Option::BarrierHighest),
        .mode = lookup.get_enum<BarrierMode>(Option::BarrierMode),
        .ratio = lookup.get_double(Option::BarrierRatio),
        .window = lookup.get_int(Option::BarrierWindow),
        .fallback = lookup.get_double(Option::BarrierFallback),
    };
}

std::unique_ptr<Barrier> make_probing(const Lookup &lookup)
{
    return std::make_unique<Probing>(adaptive_settings(lookup),
                                     lookup.get_double(Option::BarrierPower),
                                     lookup.get_bool(Option::BarrierSafeguard));
}

std::unique_ptr<Barrier> make_quality(const Lookup &lookup)
{
    return std::make_unique<Quality>(adaptive_settings(lookup));
}

std::unique_ptr<Barrier> make_centrality(const Lookup &lookup)
{
    return std::make_unique<Centrality>(adaptive_settings(lookup));
}

std::unique_ptr<Start> make_push(const Lookup &)
{
    return std::make_unique<Push>();
}

std::unique_ptr<Start> make_lsq(const Lookup &)
{
    return std::make_unique<LeastSquares>();
}

std::unique_ptr<Step> make_boundary(const Lookup &)
{
    return std::make_unique<Boundary>();
}

std::unique_ptr<Pairing> make_penalty(const Lookup &)
{
    return std::make_unique<Penalty>();
}

constexpr std::array kNormalOptions{
    Option::KktDense,
};

constexpr std::array kProbingOptions{
    Option::BarrierPower,
    Option::BarrierLowest,
    Option::BarrierHighest,
    Option::BarrierMode,
    Option::BarrierRatio,
    Option::BarrierWindow,
    Option::BarrierFallback,
    Option::BarrierSafeguard,
};

}

void add_bricks(Registry &registry)
{
    registry.add<Kkt>("augmented", {}, std::bind_front(make_augmented, std::cref(registry)));
    registry.add<Kkt>("normal", kNormalOptions, std::bind_front(make_normal, std::cref(registry)));
    registry.add<Correction>("fixed", {}, make_fixed);
    registry.add<Correction>("inertia", {}, make_inertia);
    registry.add<Globalization>("filter", {}, make_filter);
    registry.add<Globalization>("none", {}, make_none);
    registry.add<Restoration>("feasibility", {}, make_feasibility);
    registry.add<Restoration>("none", {}, make_unrestored);
    registry.add<Hessian>("exact", {}, make_exact);
    registry.add<Barrier>("monotone", {}, make_monotone);
    registry.add<Barrier>("probing", kProbingOptions, make_probing);
    registry.add<Barrier>("quality", {}, make_quality);
    registry.add<Barrier>("centrality", {}, make_centrality);
    registry.add<Start>("push", {}, make_push);
    registry.add<Start>("lsq", {}, make_lsq);
    registry.add<Step>("boundary", {}, make_boundary);
    registry.add<Pairing>("penalty", {}, make_penalty);
}

}
