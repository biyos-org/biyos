#include "model/session/session.hpp"

#include "core/env/error.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace biyos
{

namespace
{

constexpr std::string_view kResult = "result";

}

Session::Session(Env &env)
    : handle_(env), revision_{.serial = env.next_serial()}, settings_(env.options().table())
{
}

Session::Session(Env &env, const Session &source)
    : handle_(env), revision_{.serial = env.next_serial()}, model_(source.model_),
      settings_(source.settings_)
{
}

const Model &Session::model() const noexcept
{
    return model_;
}

Model &Session::change()
{
    ++revision_.edits;
    evaluation_.reset();
    return model_;
}

Revision Session::revision() const noexcept
{
    return revision_;
}

void Session::check(Revision origin) const
{
    if (origin.serial != revision_.serial)
    {
        throw Error(ErrorKind::InvalidArgument, std::string(kResult), "comes from another model");
    }
    if (origin.edits != revision_.edits)
    {
        throw Error(ErrorKind::InvalidArgument,
                    std::string(kResult),
                    "predates a change to the model");
    }
}

Settings &Session::settings() noexcept
{
    ++revision_.edits;
    return settings_;
}

const Settings &Session::settings() const noexcept
{
    return settings_;
}

Lookup Session::lookup() const
{
    return Lookup(settings_, env().options());
}

Stream Session::stream() const noexcept
{
    return Stream(env(), hooks_, *this);
}

int Session::add_hook(EventKind kind, EventLevel level, Hook hook)
{
    ++revision_.edits;
    return hooks_.add_hook(kind, level, std::move(hook));
}

void Session::delete_hook(int id)
{
    ++revision_.edits;
    hooks_.delete_hook(id);
}

Evaluation &Session::evaluation()
{
    if (evaluation_ == nullptr)
    {
        evaluation_ = std::make_unique<Evaluation>(model_, stream(), env().pool());
    }
    return *evaluation_;
}

const Evaluation *Session::cached() const noexcept
{
    return evaluation_.get();
}

bool Session::evaluating() const noexcept
{
    return evaluating_;
}

void Session::set_evaluating(bool evaluating) noexcept
{
    evaluating_ = evaluating;
}

Env &Session::env() const noexcept
{
    return handle_.env();
}

Usage &Session::usage() const noexcept
{
    return usage_;
}

}
