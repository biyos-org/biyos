#pragma once

#include "core/options/lookup.hpp"
#include "core/timing/deadline.hpp"
#include "programs.hpp"
#include "setting.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/form/form.hpp"
#include "simplex/run.hpp"

#include <gtest/gtest.h>

#include <utility>

namespace biyos::test
{

struct Ready
{
    Ready(const Program &program, simplex::Basis basis)
        : form(form_of(program)),
          run{.form = form,
              .tolerances = setting.tolerances,
              .deadline = deadline,
              .timing = setting.timing,
              .basis = std::move(basis),
              .factor = simplex::Factor(form.columns, setting.tolerances, kThreshold),
              .record = {}}
    {
        EXPECT_TRUE(run.factor.refactor(run.basis, run.timing).rejected.empty());
    }

    Setting setting;
    Lookup lookup{setting.env.options()};
    Deadline deadline{lookup, setting.env.clock(), setting.env.interrupt()};
    simplex::Form form;
    simplex::Run run;
};

}
