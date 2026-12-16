#pragma once

#include "core/env/error.hpp"

#include <gtest/gtest.h>

#include <string>

namespace biyos::test
{

template <typename Action> std::string failure(Action action, biyos::ErrorKind kind)
{
    try
    {
        action();
    }
    catch (const biyos::Error &error)
    {
        EXPECT_EQ(error.kind(), kind);
        return error.what();
    }
    ADD_FAILURE() << "no error";
    return "";
}

template <typename Action> std::string refusal(Action action)
{
    return failure(action, biyos::ErrorKind::InvalidArgument);
}

}
