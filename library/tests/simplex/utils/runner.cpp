#include "runner.hpp"

#include "core/options/lookup.hpp"
#include "core/options/table.hpp"
#include "core/timing/deadline.hpp"
#include "simplex/basis/repair.hpp"
#include "simplex/bricks.hpp"
#include "simplex/pricing/dse.hpp"
#include "simplex/ratio/flip.hpp"

#include <optional>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

simplex::Basis start_of(const simplex::Form &form)
{
    const std::vector<std::optional<basis::Status>> none(form.bounds.lower.size());
    return simplex::fitted(form.bounds, form.m(), {.statuses = none});
}

std::unique_ptr<Registry> empty_registry()
{
    return std::make_unique<Registry>(option_table());
}

}

Runner::Runner() : registry_(empty_registry())
{
    simplex::add_bricks(*registry_);
}

Runner::Runner(Factory<simplex::Pricing> pricing) : registry_(empty_registry())
{
    const auto ratio = [](const Lookup &lookup) { return std::make_unique<simplex::Flip>(lookup); };
    registry_->add_user<simplex::Pricing>("dse", std::move(pricing));
    registry_->add_user<simplex::Ratio>("flip", ratio);
}

Runner::Runner(Factory<simplex::Ratio> ratio) : registry_(empty_registry())
{
    const auto pricing = [](const Lookup &) { return std::make_unique<simplex::Dse>(); };
    registry_->add_user<simplex::Pricing>("dse", pricing);
    registry_->add_user<simplex::Ratio>("flip", std::move(ratio));
}

Env &Runner::env() noexcept
{
    return *env_;
}

const TimingTree &Runner::tree() const noexcept
{
    return tree_;
}

simplex::Outcome Runner::solve(const simplex::Form &form,
                               simplex::Basis basis,
                               simplex::Settings settings)
{
    const Lookup lookup(env_->options());
    const Deadline deadline(lookup, env_->clock(), env_->interrupt());
    const Timing timing{env_->stream(), tree_};
    return simplex::solve(form, std::move(basis), *registry_, lookup, deadline, timing, settings);
}

simplex::Outcome Runner::solve(const simplex::Form &form, simplex::Settings settings)
{
    return solve(form, start_of(form), settings);
}

simplex::Outcome Runner::solve(const Program &program, simplex::Settings settings)
{
    return solve(form_of(program), settings);
}

}
