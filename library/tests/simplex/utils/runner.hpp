#pragma once

#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/timing/timer.hpp"
#include "programs.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/engine.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"
#include "simplex/pricing/pricing.hpp"
#include "simplex/ratio/ratio.hpp"

#include <memory>

namespace biyos::test
{

class Runner
{
  public:
    Runner();
    explicit Runner(Factory<simplex::Pricing> pricing);
    explicit Runner(Factory<simplex::Ratio> ratio);

    Env &env() noexcept;
    const TimingTree &tree() const noexcept;

    simplex::Outcome solve(const simplex::Form &form,
                           simplex::Basis basis,
                           simplex::Settings settings = {});
    simplex::Outcome solve(const simplex::Form &form, simplex::Settings settings = {});
    simplex::Outcome solve(const Program &program, simplex::Settings settings = {});

  private:
    std::unique_ptr<Env> env_ = std::make_unique<Env>();
    std::unique_ptr<Registry> registry_;
    TimingTree tree_;
};

}
