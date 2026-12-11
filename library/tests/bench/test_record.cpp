#include "utils/record.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

namespace
{

using biyos::Offset;
using biyos::Real;
using biyos::bench::Record;

constexpr Real kInfinity = std::numeric_limits<Real>::infinity();
constexpr std::string_view kLines = "factor 0.5\nsize 3\nclaim exact\nbackward 2 above 1\n";
constexpr std::string_view kJson =
    R"({"outcome": "inaccurate", "times": {"factor": 0.5}, )"
    R"("figures": {"size": 3, "claim": "exact"}, "detail": "backward 2 above 1"})"
    "\n";
constexpr std::string_view kNonFinite =
    R"({"outcome": "solved", "times": {}, )"
    R"("figures": {"backward": NaN, "growth": Infinity, "floor": -Infinity}, )"
    R"("detail": "say \"a\\b\"\n"})"
    "\n";

std::string printed(const Record &record)
{
    std::ostringstream out;
    print(record, out);
    return out.str();
}

std::string last_line(const std::string &text)
{
    const std::size_t end = text.rfind('\n', text.size() - 2);
    return end == std::string::npos ? text : text.substr(end + 1);
}

TEST(RecordTest, Print)
{
    const Record record{.outcome = biyos::bench::kInaccurate,
                        .times = {{"factor", 0.5}},
                        .figures = {{"size", Offset{3}}, {"claim", "exact"}},
                        .detail = "backward 2 above 1"};
    EXPECT_EQ(printed(record), std::string(kLines) + std::string(kJson));
}

TEST(RecordTest, NonFinite)
{
    const Record record{.outcome = biyos::bench::kSolved,
                        .times = {},
                        .figures = {{"backward", std::numeric_limits<Real>::quiet_NaN()},
                                    {"growth", kInfinity},
                                    {"floor", -kInfinity}},
                        .detail = "say \"a\\b\"\n"};
    EXPECT_EQ(last_line(printed(record)), kNonFinite);
}

}
