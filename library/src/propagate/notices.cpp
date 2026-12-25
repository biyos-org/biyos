#include "propagate/notices.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/text/text.hpp"
#include "model/model.hpp"
#include "propagate/sweep.hpp"

#include <string>
#include <string_view>

namespace biyos::propagate
{

namespace
{

constexpr std::string_view kEmpty = " proves the box empty";

void describe(Event &event, Index pass, const Step &step)
{
    event.module = kModule.text();
    event.fields = {{"pass", text_of(pass)},
                    {"moved", text_of(step.moved)},
                    {"rows", text_of(step.rows)}};
}

void describe(Event &event, const Model &model, const Proof &proof)
{
    event.module = kModule.text();
    event.text = record_of(model, proof.family, proof.index) + std::string(kEmpty);
    event.fields = {{"family", std::string(noun_of(proof.family))},
                    {"index", text_of(proof.index)}};
}

}

void announce(Stream stream, Index pass, const Step &step) noexcept
{
    const auto fill = [&](Event &event) { describe(event, pass, step); };
    stream.emit(EventKind::Iteration, EventLevel::Info, fill);
}

void report(Stream stream, const Model &model, const Proof &proof) noexcept
{
    const auto fill = [&](Event &event) { describe(event, model, proof); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
}

}
