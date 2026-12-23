#pragma once

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "tree/domain.hpp"
#include "tree/store.hpp"

#include <span>
#include <string>

namespace biyos::test
{

inline std::string picture(std::span<const Real> values)
{
    std::string text;
    for (const Real value : values)
    {
        text += " " + text_of(value);
    }
    return text;
}

inline std::string picture(const tree::Box &box)
{
    return "lower" + picture(box.lower()) + "\nupper" + picture(box.upper()) + "\n";
}

inline std::string picture(const tree::Store &store, Index slot)
{
    const tree::Node &node = store.node(slot);
    std::string text = "slot " + text_of(slot) + " id " + text_of(node.id) + " state " +
                       text_of(static_cast<int>(node.state)) + " parent " + text_of(node.parent) +
                       " depth " + text_of(node.depth) + " live " + text_of(node.live) + " bound " +
                       text_of(node.bound) + " proven " + text_of(node.proven) + " estimate " +
                       text_of(node.estimate);
    if (node.state != tree::State::Free)
    {
        for (const tree::Change &change : store.changes(slot))
        {
            text += change.side == tree::Side::Lower ? ", lower " : ", upper ";
            text += text_of(change.column) + " " + text_of(change.value);
        }
    }
    return text + "\n";
}

inline std::string picture(const tree::Store &store)
{
    std::string text = "current " + text_of(store.current()) + "\n" + picture(store.box());
    try
    {
        for (Index slot = 0;; ++slot)
        {
            text += picture(store, slot);
        }
    }
    catch (const Error &)
    {
        return text;
    }
}

}
