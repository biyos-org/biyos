MOI.supports(::Optimizer, ::MOI.Name) = true

function MOI.get(opt::Optimizer, ::MOI.Name)
    name = Ref{Cstring}()
    checked(opt, LibBiyos.BIYOS_getmdlname, opt.mdl, name)
    return unsafe_string(name[])
end

function MOI.set(opt::Optimizer, ::MOI.Name, name::String)
    if isempty(name)
        checked(opt, LibBiyos.BIYOS_delmdlname, opt.mdl)
    else
        checked(opt, LibBiyos.BIYOS_setmdlname, opt.mdl, name)
    end
    return nothing
end

"""
    Family(index, size, setter, getter, remover, finder)

The entry points that name the items of one family, variables, constraints or
complements, the item of an MOI index and the number of items.
"""
struct Family
    index::Function
    size::Function
    setter::Function
    getter::Function
    remover::Function
    finder::Function
end

const VARIABLES = Family(
    column,
    opt -> length(opt.variables.indices),
    LibBiyos.BIYOS_setvarnamesp,
    LibBiyos.BIYOS_getvarnamesp,
    LibBiyos.BIYOS_delvarnamesp,
    LibBiyos.BIYOS_findvar,
)

const ROWS = Family(
    row,
    opt -> length(opt.constraints.indices),
    LibBiyos.BIYOS_setconnamesp,
    LibBiyos.BIYOS_getconnamesp,
    LibBiyos.BIYOS_delconnamesp,
    LibBiyos.BIYOS_findcon,
)

const COMPLEMENTS = Family(
    record,
    opt -> length(opt.complements.indices),
    LibBiyos.BIYOS_setcconnamesp,
    LibBiyos.BIYOS_getcconnamesp,
    LibBiyos.BIYOS_delcconnamesp,
    LibBiyos.BIYOS_findccon,
)

const Named = Union{Row{<:Form,<:Bound},Complement{<:VectorForm}}

family_of(::Row{<:Form,<:Bound}) = ROWS

family_of(::Complement{<:VectorForm}) = COMPLEMENTS

MOI.supports(::Optimizer, ::MOI.VariableName, ::Type{MOI.VariableIndex}) = true

MOI.supports(::Optimizer, ::MOI.ConstraintName, ::Type{<:Named}) = true

function MOI.get(opt::Optimizer, ::MOI.VariableName, x::MOI.VariableIndex)
    return name_of(opt, VARIABLES, x)
end

function MOI.set(
    opt::Optimizer,
    ::MOI.VariableName,
    x::MOI.VariableIndex,
    name::String,
)
    set_name(opt, VARIABLES, x, name)
    return nothing
end

function MOI.get(opt::Optimizer, ::MOI.ConstraintName, c::Named)
    return name_of(opt, family_of(c), c)
end

function MOI.set(opt::Optimizer, ::MOI.ConstraintName, c::Named, name::String)
    set_name(opt, family_of(c), c, name)
    return nothing
end

function MOI.set(::Optimizer, ::MOI.ConstraintName, ::VariableSet, ::String)
    throw(MOI.VariableIndexConstraintNameError())
end

function MOI.get(opt::Optimizer, ::Type{MOI.VariableIndex}, name::String)
    found = find(opt, VARIABLES, name)
    return found === nothing ? nothing : variable(opt, found)
end

function MOI.get(opt::Optimizer, ::Type{MOI.ConstraintIndex}, name::String)
    con = find(opt, ROWS, name)
    ccon = find(opt, COMPLEMENTS, name)
    if con !== nothing && ccon !== nothing
        message = "biyos: a constraint and a complement have the name $name"
        throw(ErrorException(message))
    elseif con !== nothing
        i = index_at(opt.constraints, con)
        return Row{opt.rows[i]...}(i)
    elseif ccon !== nothing
        i = index_at(opt.complements, ccon)
        return Complement{opt.pairings[i].form}(i)
    end
    return nothing
end

function MOI.get(opt::Optimizer, ::Type{C}, name::String) where {C<:Named}
    found = MOI.get(opt, MOI.ConstraintIndex, name)
    return found isa C ? found : nothing
end

function name_of(opt::Optimizer, family::Family, index)
    MOI.throw_if_not_valid(opt, index)
    name = Ref{Cstring}()
    checked(opt, family.getter, opt.mdl, 1, Ref(family.index(opt, index)), name)
    return unsafe_string(name[])
end

function set_name(opt::Optimizer, family::Family, index, name::String)
    MOI.throw_if_not_valid(opt, index)
    item = Ref(family.index(opt, index))
    if isempty(name)
        checked(opt, family.remover, opt.mdl, 1, item)
        return nothing
    end
    GC.@preserve name begin
        text = Ref(Base.unsafe_convert(Cstring, name))
        checked(opt, family.setter, opt.mdl, 1, item, text)
    end
    return nothing
end

"""
    find(opt, family, name)

The item of `family` that alone holds `name`, or `nothing` when none holds it.
`BIYOS_find*` refuses a name that no item or several hold, and only the second
is an error for MOI, so a refusal looks for a holder.
"""
function find(opt::Optimizer, family::Family, name::String)
    item = Ref{LibBiyos.BIYOS_index}()
    status = GC.@preserve name begin
        text = Ref(Base.unsafe_convert(Cstring, name))
        search() = family.finder(opt.mdl, 1, text, item)
        quietly(() -> guard(search, opt.relay), opt.relay)
    end
    if status == LibBiyos.BIYOS_OK
        return item[]
    end
    message = last_error(opt.relay.env)
    if !(name in names_of(opt, family, items_of(opt, family)))
        return nothing
    end
    throw(ErrorException("biyos: " * message))
end

function items_of(opt::Optimizer, family::Family)
    return LibBiyos.BIYOS_index.(0:(family.size(opt)-1))
end

function names_of(opt::Optimizer, family::Family, items)
    n = length(items)
    names = Vector{Cstring}(undef, n)
    checked(opt, family.getter, opt.mdl, n, items, names)
    return unsafe_string.(names)
end

function has_names(opt::Optimizer, family::Family, items)
    return any(!isempty, names_of(opt, family, items))
end

function MOI.get(opt::Optimizer, ::MOI.ListOfVariableAttributesSet)
    held = MOI.AbstractVariableAttribute[]
    items = items_of(opt, VARIABLES)
    if has_names(opt, VARIABLES, items)
        push!(held, MOI.VariableName())
    end
    if has_starts(opt, PRIMAL_STARTS, items)
        push!(held, MOI.VariablePrimalStart())
    end
    return held
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ListOfConstraintAttributesSet{F,S},
) where {F<:Form,S<:Bound}
    held = MOI.AbstractConstraintAttribute[]
    rows = MOI.get(opt, MOI.ListOfConstraintIndices{F,S}())
    cons = row.(Ref(opt), rows)
    if has_names(opt, ROWS, cons)
        push!(held, MOI.ConstraintName())
    end
    if has_starts(opt, DUAL_STARTS, cons)
        push!(held, MOI.ConstraintDualStart())
    end
    return held
end

function MOI.get(
    opt::Optimizer,
    ::MOI.ListOfConstraintAttributesSet{F,MOI.Complements},
) where {F<:VectorForm}
    held = MOI.AbstractConstraintAttribute[]
    complements = MOI.get(opt, MOI.ListOfConstraintIndices{F,MOI.Complements}())
    if has_names(opt, COMPLEMENTS, record.(Ref(opt), complements))
        push!(held, MOI.ConstraintName())
    end
    return held
end

function MOI.get(
    ::Optimizer,
    ::MOI.ListOfConstraintAttributesSet{MOI.VariableIndex,<:Domain},
)
    return MOI.AbstractConstraintAttribute[]
end
