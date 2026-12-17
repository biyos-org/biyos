#pragma once

#include "core/env/env.hpp"
#include "presolve/reduce/reduce.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string_view>

namespace biyos::test
{

class Registered : public testing::Test
{
  protected:
    Registered();

    std::unique_ptr<presolve::Presolver> made(std::string_view name) const;

    Env env_;
};

std::unique_ptr<Env> presolve_env();

}
