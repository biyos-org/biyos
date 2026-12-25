limits(set::MOI.GreaterThan) = (set.lower, Inf)

limits(set::MOI.LessThan) = (-Inf, set.upper)

limits(set::MOI.EqualTo) = (set.value, set.value)

limits(set::MOI.Interval) = (set.lower, set.upper)

limits(::Nothing) = (-Inf, Inf)

set_of(::Type{MOI.GreaterThan{Float64}}, lb, ub) = MOI.GreaterThan(lb)

set_of(::Type{MOI.LessThan{Float64}}, lb, ub) = MOI.LessThan(ub)

set_of(::Type{MOI.EqualTo{Float64}}, lb, ub) = MOI.EqualTo(lb)

set_of(::Type{MOI.Interval{Float64}}, lb, ub) = MOI.Interval(lb, ub)

has_lower(::Type{<:Bound}) = true

has_lower(::Type{MOI.LessThan{Float64}}) = false

has_upper(::Type{<:Bound}) = true

has_upper(::Type{MOI.GreaterThan{Float64}}) = false
