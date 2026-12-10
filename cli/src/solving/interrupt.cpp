#include "solving/interrupt.hpp"

#include <atomic>
#include <csignal>
#include <stdexcept>

namespace biyos::cli
{

namespace
{

std::atomic<BIYOS_env *> held_env{nullptr};

static_assert(std::atomic<BIYOS_env *>::is_always_lock_free);

void stop_solve(int)
{
    BIYOS_env *env = held_env.load();
    if (env != nullptr)
    {
        BIYOS_interrupt(env);
    }
}

}

Interrupt::Interrupt(BIYOS_env *env) : previous_(std::signal(SIGINT, stop_solve))
{
    if (previous_ == SIG_ERR)
    {
        throw std::runtime_error("cannot catch Ctrl-C");
    }
    held_env.store(env);
}

Interrupt::~Interrupt()
{
    held_env.store(nullptr);
    std::signal(SIGINT, previous_);
}

}
