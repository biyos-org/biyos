#include "branch/rule.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace biyos::branch
{

namespace
{

constexpr std::string_view kObject = "branching rule";

void check_length(std::string_view what, std::size_t length, Index columns)
{
    if (length == to_size(columns))
    {
        return;
    }
    const std::string found = std::string(what) + " of length " + text_of(length);
    const std::string message = found + " for " + text_of(columns) + " columns";
    throw Error(ErrorKind::Internal, std::string(kObject), message);
}

void check_finite(std::span<const Real> point)
{
    const std::size_t at = first_nonfinite(point);
    if (at == point.size())
    {
        return;
    }
    const std::string message = "point not finite at column " + text_of(at);
    throw Error(ErrorKind::Internal, std::string(kObject), message);
}

}

Split BranchingRule::split(const Subject &subject, Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "branch", "split");
    const Index columns = subject.model.n_variables();
    check_length("box", subject.box.lower().size(), columns);
    if (subject.point)
    {
        check_length("point", subject.point->size(), columns);
        check_finite(*subject.point);
    }
    return do_split(subject);
}

}
