#pragma once

#include "core/bricks/brick.hpp"
#include "core/options/options.hpp"

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos
{

class Lookup;

template <role R> using Factory = std::function<std::unique_ptr<R>(const Lookup &)>;

std::string label_of(std::string_view role, std::string_view name);

class Registry
{
  public:
    explicit Registry(std::span<const OptionSpec> specs);
    Registry(const Registry &) = delete;
    Registry &operator=(const Registry &) = delete;

    template <role R>
    void add(std::string_view name, std::span<const Option> options, Factory<R> factory)
    {
        insert(R::kRole, name, Origin::Native, options, Maker(std::move(factory)));
    }

    template <role R> void add_user(std::string_view name, Factory<R> factory)
    {
        insert(R::kRole, name, Origin::User, {}, Maker(std::move(factory)));
    }

    template <role R> void remove(std::string_view name) { erase(R::kRole, name); }

    template <role R> std::unique_ptr<R> make(std::string_view name, const Lookup &lookup) const
    {
        return std::unique_ptr<R>(static_cast<R *>(built(R::kRole, name, lookup).release()));
    }

    template <selectable R> std::unique_ptr<R> select(const Lookup &lookup) const
    {
        return make<R>(chosen(R::kRole, R::kOption, lookup), lookup);
    }

    template <role R> std::vector<std::string> names() const { return names_of(R::kRole); }

    template <role R> std::span<const Option> options(std::string_view name) const
    {
        return row(R::kRole, name).options;
    }

    template <role R, typename F> const F *factory_of(std::string_view name) const
    {
        const Factory<R> *factory = row(R::kRole, name).make.template target<Factory<R>>();
        return factory == nullptr ? nullptr : factory->template target<F>();
    }

  private:
    using Maker = std::function<std::unique_ptr<Brick>(const Lookup &)>;

    enum class Origin
    {
        Native,
        User,
    };

    struct Row
    {
        std::string role;
        std::string name;
        Origin origin;
        std::vector<Option> options;
        Maker make;
    };

    using Key = std::pair<std::string_view, std::string_view>;
    using Rows = std::vector<Row>;

    static Key key(const Row &row) noexcept;
    static bool owns(const Row &row, Option option);

    void insert(std::string_view role,
                std::string_view name,
                Origin origin,
                std::span<const Option> options,
                Maker make);
    void erase(std::string_view role, std::string_view name);
    Rows::const_iterator find(std::string_view role, std::string_view name) const;
    Rows::const_iterator position(std::string_view role, std::string_view name) const;
    const Row &row(std::string_view role, std::string_view name) const;
    std::unique_ptr<Brick> built(std::string_view role,
                                 std::string_view name,
                                 const Lookup &lookup) const;
    std::vector<std::string> names_of(std::string_view role) const;
    std::string_view chosen(std::string_view role, Option option, const Lookup &lookup) const;
    void check_options(std::span<const Option> options) const;

    std::span<const OptionSpec> specs_;
    Rows rows_;
};

}
