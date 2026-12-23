#include "core/bricks/registry.hpp"

#include "core/env/error.hpp"
#include "core/options/lookup.hpp"
#include "core/options/table.hpp"
#include "core/options/text.hpp"
#include "core/text/text.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos
{

std::string label_of(std::string_view role, std::string_view name)
{
    return std::string(role) + " brick '" + std::string(name) + "'";
}

Registry::Registry(std::span<const OptionSpec> specs) : specs_(specs) {}

void Registry::insert(std::string_view role,
                      std::string_view name,
                      Origin origin,
                      std::span<const Option> options,
                      Maker make)
{
    if (name.empty())
    {
        throw Error(ErrorKind::InvalidArgument, "brick name", "is empty");
    }
    if (find(role, name) != rows_.end())
    {
        throw Error(ErrorKind::InvalidArgument, label_of(role, name), "is already registered");
    }
    check_options(options);
    rows_.push_back(Row{
        .role = std::string(role),
        .name = std::string(name),
        .origin = origin,
        .options = {options.begin(), options.end()},
        .make = std::move(make),
    });
}

void Registry::check_options(std::span<const Option> options) const
{
    for (const Option option : options)
    {
        row_of(specs_, option);
        const auto holds = [&](const Row &found) { return owns(found, option); };
        const auto owner = std::ranges::find_if(rows_, holds);
        if (owner != rows_.end())
        {
            const std::string id = "option " + text_of(static_cast<int>(option));
            throw Error(ErrorKind::Internal,
                        id,
                        "belongs to " + label_of(owner->role, owner->name));
        }
    }
}

void Registry::erase(std::string_view role, std::string_view name)
{
    const auto found = position(role, name);
    if (found->origin == Origin::Native)
    {
        throw Error(ErrorKind::InvalidArgument, label_of(role, name), "is native, not removable");
    }
    rows_.erase(found);
}

Registry::Rows::const_iterator Registry::find(std::string_view role, std::string_view name) const
{
    return std::ranges::find(rows_, Key(role, name), key);
}

Registry::Rows::const_iterator Registry::position(std::string_view role,
                                                  std::string_view name) const
{
    const auto found = find(role, name);
    if (found == rows_.end())
    {
        throw Error(ErrorKind::InvalidArgument, label_of(role, name), "is not registered");
    }
    return found;
}

const Registry::Row &Registry::row(std::string_view role, std::string_view name) const
{
    return *position(role, name);
}

std::unique_ptr<Brick> Registry::built(std::string_view role,
                                       std::string_view name,
                                       const Lookup &lookup) const
{
    std::unique_ptr<Brick> brick = row(role, name).make(lookup);
    if (!brick)
    {
        throw Error(ErrorKind::Internal, label_of(role, name), "was not made");
    }
    return brick;
}

std::vector<std::string> Registry::names_of(std::string_view role) const
{
    std::vector<std::string> names;
    for (const Row &found : rows_)
    {
        if (found.role == role)
        {
            names.push_back(found.name);
        }
    }
    return names;
}

Registry::Key Registry::key(const Row &row) noexcept
{
    return {row.role, row.name};
}

bool Registry::owns(const Row &row, Option option)
{
    return std::ranges::find(row.options, option) != row.options.end();
}

std::string_view Registry::chosen(std::string_view role, Option option, const Lookup &lookup) const
{
    const std::string_view name = lookup.get_string(option);
    if (find(role, name) == rows_.end())
    {
        const std::string reason = "'" + std::string(name) + "' is not one of ";
        throw Error(ErrorKind::InvalidArgument,
                    subject(row_of(specs_, option).name),
                    reason + joined(names_of(role)));
    }
    return name;
}

}
