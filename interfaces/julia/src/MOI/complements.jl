const Complement{F} = MOI.ConstraintIndex{F,MOI.Complements}

function MOI.supports_constraint(
    ::Optimizer,
    ::Type{<:VectorForm},
    ::Type{MOI.Complements},
)
    return true
end

function MOI.add_constraint(
    opt::Optimizer,
    f::F,
    set::MOI.Complements,
) where {F<:VectorForm}
    check_dimension(f, set)
    entries = MOI.Utilities.scalarize(f)
    n = length(entries) ÷ 2
    paired = [paired_variable(opt, entry) for entry in entries[(n+1):end]]
    facing = [merged(opt, entry) for entry in entries[1:n]]
    fun2 = new_functions(opt, facing)
    fun1 = new_functions(opt, convert.(Affine, paired))
    lb, ub = bounds_of(opt, paired)
    adder = LibBiyos.BIYOS_addccon
    checked(opt, adder, opt.mdl, n, fun1, fun2, lb, ub, C_NULL)
    i = first(add!(opt.complements, n))
    opt.pairings[i] = Pairing(F, paired, pinned_variables(f, paired))
    return Complement{F}(i)
end

function check_dimension(f::VectorForm, set::MOI.Complements)
    n = MOI.output_dimension(f)
    if n != MOI.dimension(set)
        message = "a function of dimension $n is not in $set"
        throw(DimensionMismatch(message))
    end
    if n == 0
        throw(ArgumentError("biyos takes complements of at least one pair"))
    end
    return nothing
end

function paired_variable(opt::Optimizer, entry)
    x = variable_in(opt, entry)
    if x === nothing
        message = "biyos pairs a function with one variable, not with $entry"
        throw(ArgumentError(message))
    end
    MOI.throw_if_not_valid(opt, x)
    return x
end

pinned_variables(f::MOI.VectorOfVariables, _) = copy(f.variables)

pinned_variables(::VectorForm, paired) = paired

function check_unpinned(opt::Optimizer, xs)
    leaving = Set(xs)
    for pairing in values(opt.pairings), x in pairing.pinned
        if x in leaving
            why = "a complement needs it and has to be deleted first"
            throw(MOI.DeleteNotAllowed(x, why))
        end
    end
    return nothing
end

merged(opt::Optimizer, x::MOI.VariableIndex) = merged(opt, convert(Affine, x))

"""
    variable_in(opt, entry)

The variable `entry` stands for, written `x`, `1.0 x + 0.0`, `+(x)` or
`+(*(1.0, x))`, or `nothing` for any other function.
"""
variable_in(::Optimizer, _) = nothing

variable_in(::Optimizer, x::MOI.VariableIndex) = x

function variable_in(opt::Optimizer, f::Scalar)
    g = merged(opt, f)
    terms = linear_terms_of(g)
    is_linear = iszero(g.constant) && isempty(quadratic_terms_of(g))
    if is_linear && length(terms) == 1 && isone(only(terms).coefficient)
        return only(terms).variable
    end
    return nothing
end

function variable_in(opt::Optimizer, f::Nonlinear)
    n = length(f.args)
    is_sum = f.head == :+ && n == 1
    is_product = f.head == :* && n == 2 && isequal(first(f.args), 1)
    return is_sum || is_product ? variable_in(opt, last(f.args)) : nothing
end

function bounds_of(opt::Optimizer, xs)
    n = length(xs)
    lb = Vector{Float64}(undef, n)
    ub = Vector{Float64}(undef, n)
    vars = column.(Ref(opt), xs)
    checked(opt, LibBiyos.BIYOS_getvarbndsp, opt.mdl, n, vars, lb, ub)
    return lb, ub
end

"""
    copy_bounds(opt)

Give each biyos complement the bounds its variable has now. They change after
the complement is added, and only a solve reads those of the complement.
"""
function copy_bounds(opt::Optimizer)
    paired = MOI.VariableIndex[]
    for i in opt.complements.indices
        if haskey(opt.pairings, i)
            append!(paired, opt.pairings[i].paired)
        end
    end
    lb, ub = bounds_of(opt, paired)
    setter = LibBiyos.BIYOS_setcconbndrg
    checked(opt, setter, opt.mdl, 0, length(paired), lb, ub)
    return nothing
end

function MOI.delete(opt::Optimizer, c::Complement{<:VectorForm})
    MOI.throw_if_not_valid(opt, c)
    beg, stop = records(opt, c)
    fun1, fun2 = functions_in(opt, c)
    map = Vector{LibBiyos.BIYOS_index}(undef, length(opt.complements.indices))
    checked(opt, LibBiyos.BIYOS_delcconrg, opt.mdl, beg, stop, map)
    renumber!(opt, opt.complements, map)
    delete!(opt.pairings, c.value)
    delete_functions(opt, [fun1; fun2])
    return nothing
end

function record(opt::Optimizer, c::Complement)
    return LibBiyos.BIYOS_index(opt.complements.positions[c.value])
end

"""
    records(opt, c)

The biyos complements of `c`, one for each pair, as the first and one past the
last. They are added and deleted together, so nothing comes between them.
"""
function records(opt::Optimizer, c::Complement)
    beg = record(opt, c)
    return beg, beg + length(opt.pairings[c.value].paired)
end

function functions_in(opt::Optimizer, c::Complement)
    beg, stop = records(opt, c)
    fun1 = Vector{LibBiyos.BIYOS_index}(undef, stop - beg)
    fun2 = Vector{LibBiyos.BIYOS_index}(undef, stop - beg)
    getter = LibBiyos.BIYOS_getcconrg
    checked(opt, getter, opt.mdl, beg, stop, fun1, fun2, C_NULL, C_NULL)
    return fun1, fun2
end

function MOI.is_valid(opt::Optimizer, c::Complement{F}) where {F<:VectorForm}
    held = get(opt.pairings, c.value, nothing)
    return held !== nothing && held.form == F
end

function MOI.get(
    opt::Optimizer,
    ::MOI.NumberOfConstraints{F,MOI.Complements},
) where {F<:VectorForm}
    return count(pairing -> pairing.form == F, values(opt.pairings))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ListOfConstraintIndices{F,MOI.Complements},
) where {F<:VectorForm}
    held = findall(pairing -> pairing.form == F, opt.pairings)
    return Complement{F}.(sort!(held))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintFunction,
    c::Complement{F},
) where {F<:VectorForm}
    MOI.throw_if_not_valid(opt, c)
    S = MOI.Utilities.scalar_type(F)
    _, fun2 = functions_in(opt, c)
    facing = [function_of(opt, fun, S) for fun in fun2]
    paired = convert.(S, opt.pairings[c.value].paired)
    return MOI.Utilities.vectorize([facing; paired])
end

function function_of(opt::Optimizer, fun, ::Type{MOI.VariableIndex})
    return convert(MOI.VariableIndex, function_of(opt, fun, Affine))
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ConstraintSet,
    c::Complement{<:VectorForm},
)
    MOI.throw_if_not_valid(opt, c)
    return MOI.Complements(2 * length(opt.pairings[c.value].paired))
end
