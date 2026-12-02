#include "core/env/fault.hpp"
#include "core/env/pool.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <stdexcept>
#include <string>

namespace
{

using biyos::Fault;
using biyos::Pool;

constexpr std::size_t kChunks = 64;
constexpr std::size_t kThreads = 8;

void fail(Fault &fault, std::size_t chunk) noexcept
{
    try
    {
        throw std::runtime_error(std::to_string(chunk));
    }
    catch (...)
    {
        fault.keep(chunk);
    }
}

std::string raised(const Fault &fault)
{
    try
    {
        fault.raise();
    }
    catch (const std::runtime_error &error)
    {
        return error.what();
    }
    return "none";
}

struct Failing
{
    Fault &fault;

    void operator()(std::size_t chunk, std::size_t) const noexcept
    {
        if (chunk % 3 == 2)
        {
            fail(fault, chunk);
        }
    }
};

TEST(FaultTest, Empty)
{
    const Fault fault;
    EXPECT_NO_THROW(fault.raise());
}

TEST(FaultTest, First)
{
    Fault fault;
    fail(fault, 5);
    fail(fault, 2);
    fail(fault, 7);
    EXPECT_EQ(raised(fault), "2");
}

TEST(FaultTest, Pool)
{
    Pool pool(kThreads);
    Fault fault;
    Failing failing{.fault = fault};
    pool.run(kThreads, kChunks, failing);
    EXPECT_EQ(raised(fault), "2");
}

}
