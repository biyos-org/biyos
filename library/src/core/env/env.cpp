#include "core/env/env.hpp"

#include "core/env/error.hpp"
#include "core/events/stream.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace biyos
{

namespace
{

std::unique_ptr<Clock> checked(std::unique_ptr<Clock> clock)
{
    if (!clock)
    {
        throw Error(ErrorKind::InvalidArgument, "clock", "is null");
    }
    return clock;
}

}

Env::Env() : Env(std::make_unique<SystemClock>()) {}

Env::Env(std::unique_ptr<Clock> clock)
    : clock_(checked(std::move(clock))), events_(clock_->wall_time()), options_(*this),
      registry_(options_.table())
{
}

Env::Env(std::unique_ptr<Clock> clock, std::span<const OptionSpec> table)
    : clock_(checked(std::move(clock))), events_(clock_->wall_time()), options_(table, *this),
      registry_(options_.table())
{
}

Env::Env(std::unique_ptr<Clock> clock, std::size_t hardware)
    : clock_(checked(std::move(clock))), events_(clock_->wall_time()), options_(*this),
      registry_(options_.table()), pool_(hardware)
{
}

Options &Env::options() noexcept
{
    return options_;
}

const Options &Env::options() const noexcept
{
    return options_;
}

const Clock &Env::clock() const noexcept
{
    return *clock_;
}

Events &Env::events() noexcept
{
    return events_;
}

const Events &Env::events() const noexcept
{
    return events_;
}

Stream Env::stream() noexcept
{
    return Stream(*this);
}

Interrupt &Env::interrupt() noexcept
{
    return interrupt_;
}

const Interrupt &Env::interrupt() const noexcept
{
    return interrupt_;
}

RecordView Env::last_error() const noexcept
{
    return records_.get();
}

ErrorScope::ErrorScope(Env &env) noexcept
    : env_(env), delivery_(env.events().delivery()),
      outer_(delivery_ == nullptr ? nullptr : delivery_->scope)
{
    if (delivery_ != nullptr)
    {
        delivery_->scope = this;
    }
}

ErrorScope::~ErrorScope()
{
    if (swapped_)
    {
        env_.records_.swap(kept_);
    }
    if (delivery_ != nullptr)
    {
        delivery_->scope = outer_;
    }
}

ErrorScope *Env::scope() noexcept
{
    const Deliveries::State *const delivery = events_.delivery();
    return delivery == nullptr ? nullptr : delivery->scope;
}

void Env::record(ErrorKind kind, std::string_view text, const Session *session) noexcept
{
    ErrorScope *const open = scope();
    if (open != nullptr && !open->swapped_)
    {
        open->swapped_ = true;
        records_.swap(open->kept_);
    }
    records_.put(kind, session, text);
}

std::size_t Env::handles() const noexcept
{
    return handles_.load();
}

std::uint64_t Env::next_serial() noexcept
{
    return ++serials_;
}

Usage &Env::usage() noexcept
{
    return usage_;
}

Pool &Env::pool() noexcept
{
    return pool_;
}

Registry &Env::registry() noexcept
{
    return registry_;
}

const Registry &Env::registry() const noexcept
{
    return registry_;
}

Env::Handle::Handle(Env &env) noexcept : env_(env)
{
    ++env_.handles_;
}

Env::Handle::~Handle()
{
    --env_.handles_;
}

Env &Env::Handle::env() const noexcept
{
    return env_;
}

}
