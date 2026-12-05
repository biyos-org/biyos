#pragma once

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace biyos::test
{

inline std::string temp_path(std::string_view name)
{
    const testing::TestInfo *test = testing::UnitTest::GetInstance()->current_test_info();
    return testing::TempDir() + test->test_suite_name() + "_" + test->name() + "_" +
           std::string(name);
}

}
