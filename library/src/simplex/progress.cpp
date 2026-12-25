#include "simplex/progress.hpp"

#include "core/events/event.hpp"
#include "core/text/text.hpp"

namespace biyos::simplex
{

namespace
{

void describe(Event &event, const Progress &progress)
{
    event.module = "simplex";
    event.fields = {{"iter", text_of(progress.iteration)},
                    {"phase", text_of(progress.phase)},
                    {"obj", text_of(progress.objective)},
                    {"primal", text_of(progress.primal)},
                    {"dual", text_of(progress.dual)},
                    {"flips", text_of(progress.flips)},
                    {"shifts", text_of(progress.shifts)},
                    {"nnz", text_of(progress.nonzeros)}};
}

}

void announce(Stream stream, const Progress &progress) noexcept
{
    const auto fill = [&](Event &event) { describe(event, progress); };
    stream.emit(EventKind::Iteration, EventLevel::Info, fill);
}

}
