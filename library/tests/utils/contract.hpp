#pragma once

#include "core/bricks/brick.hpp"
#include "core/env/env.hpp"
#include "core/options/lookup.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace biyos::test
{

template <role R, auto Build> class Contract : public testing::TestWithParam<std::string>
{
  protected:
    std::unique_ptr<R> made() const
    {
        return env_->registry().template make<R>(GetParam(), Lookup(env_->options()));
    }

    std::unique_ptr<Env> env_ = Build();
};

template <role R, auto Build> std::vector<std::string> registered()
{
    return Build()->registry().template names<R>();
}

inline std::string brick_name(const testing::TestParamInfo<std::string> &info)
{
    return info.param;
}

}
