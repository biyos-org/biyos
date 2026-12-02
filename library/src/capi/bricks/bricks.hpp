#pragma once

#include "capi/bricks/bound.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/table.hpp"
#include "core/bricks/brick.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"

#include <concepts>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace biyos::capi
{

template <typename A>
concept adapter = sized_table<typename A::Table> && role<typename A::Role> &&
                  std::derived_from<A, typename A::Role> &&
                  std::constructible_from<A, const Bound<typename A::Table> &> &&
                  requires(const typename A::Table &table) {
                      A::check(table);
                      { A::kFirst } -> std::convertible_to<std::size_t>;
                  };

template <adapter A> struct Adapted
{
    Bound<typename A::Table> bound;

    std::unique_ptr<typename A::Role> operator()(const Lookup &) const
    {
        return std::make_unique<A>(bound);
    }
};

template <adapter A>
void add_brick(Env &env, const char *name, const typename A::Table *table, void *data)
{
    using R = typename A::Role;
    const std::string_view given(require(name, "name"));
    const typename A::Table read = read_table(table, A::kFirst);
    A::check(read);
    Adapted<A> made{.bound = {.table = read, .data = data, .label = label_of(R::kRole, given)}};
    writable(env).registry().template add_user<R>(given, std::move(made));
}

template <role R> void remove_brick(Env &env, const char *name)
{
    writable(env).registry().template remove<R>(require(name, "name"));
}

}
