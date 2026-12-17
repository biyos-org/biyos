#include "ipm/utils/progress.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/text/text.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/kkt/kkt.hpp"

#include <string>
#include <string_view>

namespace biyos::ipm
{

namespace
{

void describe(Event &event, const Progress &progress)
{
    event.module = "ipm";
    event.fields = {{"iter", text_of(progress.iteration)},
                    {"obj", text_of(progress.objective)},
                    {"primal", text_of(progress.primal)},
                    {"dual", text_of(progress.dual)},
                    {"compl", text_of(progress.complementarity)},
                    {"mu", text_of(progress.mu)},
                    {"sigma", text_of(progress.sigma)},
                    {"clipped", progress.clipped ? "1" : "0"},
                    {"mode", std::string(name_of(progress.mode))},
                    {"step", text_of(progress.step)},
                    {"zstep", text_of(progress.zstep)},
                    {"delta", text_of(progress.delta)},
                    {"deltac", text_of(progress.deltac)},
                    {"factors", text_of(progress.factors)},
                    {"berr", text_of(progress.accuracy.backward)},
                    {"inexact", progress.accuracy.inexact ? "1" : "0"},
                    {"trials", text_of(progress.trials)},
                    {"nonfinite", text_of(progress.nonfinite)},
                    {"moved", text_of(progress.moved)},
                    {"theta", text_of(progress.theta)},
                    {"accept", std::string(name_of(progress.accept))}};
}

void describe(Event &event, std::string_view text)
{
    event.module = "ipm";
    event.text = text;
}

void send(Stream stream, EventLevel level, std::string_view text) noexcept
{
    const auto fill = [&](Event &event) { describe(event, text); };
    stream.emit(EventKind::Message, level, fill);
}

}

void announce(Stream stream, const Progress &progress) noexcept
{
    const auto fill = [&](Event &event) { describe(event, progress); };
    stream.emit(EventKind::Iteration, EventLevel::Info, fill);
}

void warn(Stream stream, const std::string &text) noexcept
{
    send(stream, EventLevel::Warning, text);
}

void inform(Stream stream, const std::string &text) noexcept
{
    send(stream, EventLevel::Info, text);
}

void debug(Stream stream, std::string_view text) noexcept
{
    send(stream, EventLevel::Debug, text);
}

}
