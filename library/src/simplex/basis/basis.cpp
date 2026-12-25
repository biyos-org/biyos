#include "simplex/basis/basis.hpp"

#include "core/env/error.hpp"
#include "core/text/text.hpp"

#include <string>
#include <utility>

namespace biyos::simplex
{

namespace
{

using basis::Status;

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::Internal, "basis", reason);
}

void check_status(Status status)
{
    if (status == Status::Basic)
    {
        refuse("a nonbasic status is needed");
    }
}

}

Basis::Basis(Index rows, std::vector<Status> statuses) : statuses_(std::move(statuses))
{
    if (rows < 0 || to_size(rows) > statuses_.size())
    {
        refuse(text_of(rows) + " rows for " + text_of(statuses_.size()) + " statuses");
    }
    header_.reserve(to_size(rows));
    for (std::size_t j = 0; j < statuses_.size(); ++j)
    {
        if (statuses_[j] != Status::Basic)
        {
            continue;
        }
        if (header_.size() == to_size(rows))
        {
            refuse("more basic variables than " + text_of(rows) + " rows");
        }
        header_.push_back(to_index(j));
    }
    header_.resize(to_size(rows), kVacant);
}

std::span<const Status> Basis::statuses() const noexcept
{
    return statuses_;
}

std::span<const Index> Basis::header() const noexcept
{
    return header_;
}

Index Basis::logical(Index row) const
{
    if (row < 0 || to_size(row) >= header_.size())
    {
        refuse("row " + text_of(row) + " is out of range");
    }
    return to_index(statuses_.size() - header_.size()) + row;
}

void Basis::move(Index variable, Status status)
{
    check_nonbasic(variable);
    check_status(status);
    statuses_[to_size(variable)] = status;
}

void Basis::exchange(const Exchange &change)
{
    const Index held = held_at(change.position);
    if (held == kVacant)
    {
        refuse("position " + text_of(change.position) + " holds no variable");
    }
    check_nonbasic(change.entering);
    check_status(change.leaving);
    statuses_[to_size(held)] = change.leaving;
    hold(change.position, change.entering);
}

void Basis::fill(Index position, Index entering)
{
    const Index held = held_at(position);
    if (held != kVacant)
    {
        refuse("position " + text_of(position) + " holds variable " + text_of(held));
    }
    check_nonbasic(entering);
    hold(position, entering);
}

Index Basis::held_at(Index position) const
{
    if (position < 0 || to_size(position) >= header_.size())
    {
        refuse("position " + text_of(position) + " is out of range");
    }
    return header_[to_size(position)];
}

void Basis::check_nonbasic(Index variable) const
{
    if (variable < 0 || to_size(variable) >= statuses_.size())
    {
        refuse("variable " + text_of(variable) + " is out of range");
    }
    if (statuses_[to_size(variable)] == Status::Basic)
    {
        refuse("variable " + text_of(variable) + " is basic");
    }
}

void Basis::hold(Index position, Index entering) noexcept
{
    header_[to_size(position)] = entering;
    statuses_[to_size(entering)] = Status::Basic;
}

}
