#pragma once

#include "biyos/biyos.h"

#include <gtest/gtest.h>

namespace biyos::test
{

inline BIYOS_result *solved(BIYOS_model *mdl)
{
    BIYOS_result *res = nullptr;
    EXPECT_EQ(BIYOS_solve(mdl, &res), BIYOS_OK);
    EXPECT_NE(res, nullptr);
    return res;
}

}
