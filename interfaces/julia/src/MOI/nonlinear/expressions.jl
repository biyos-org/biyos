"""
The biyos operator of each MOI head. A head missing from it makes the function
unsupported.
"""
const OPERATORS = Dict{Symbol,Int}(
    :+ => LibBiyos.BIYOS_OP_SUM,
    :- => LibBiyos.BIYOS_OP_NEG,
    :* => LibBiyos.BIYOS_OP_PROD,
    :/ => LibBiyos.BIYOS_OP_DIV,
    :^ => LibBiyos.BIYOS_OP_POW,
    :exp => LibBiyos.BIYOS_OP_EXP,
    :log => LibBiyos.BIYOS_OP_LOG,
    :sqrt => LibBiyos.BIYOS_OP_SQRT,
    :sin => LibBiyos.BIYOS_OP_SIN,
    :cos => LibBiyos.BIYOS_OP_COS,
    :tan => LibBiyos.BIYOS_OP_TAN,
    :abs => LibBiyos.BIYOS_OP_ABS,
    :max => LibBiyos.BIYOS_OP_MAX,
    :min => LibBiyos.BIYOS_OP_MIN,
    :asin => LibBiyos.BIYOS_OP_ASIN,
    :acos => LibBiyos.BIYOS_OP_ACOS,
    :atan => LibBiyos.BIYOS_OP_ATAN,
    :sinh => LibBiyos.BIYOS_OP_SINH,
    :cosh => LibBiyos.BIYOS_OP_COSH,
    :tanh => LibBiyos.BIYOS_OP_TANH,
    :asinh => LibBiyos.BIYOS_OP_ASINH,
    :acosh => LibBiyos.BIYOS_OP_ACOSH,
    :atanh => LibBiyos.BIYOS_OP_ATANH,
    :erf => LibBiyos.BIYOS_OP_ERF,
    :<= => LibBiyos.BIYOS_OP_LE,
    :>= => LibBiyos.BIYOS_OP_GE,
    :(==) => LibBiyos.BIYOS_OP_EQ,
    :< => LibBiyos.BIYOS_OP_LT,
    :> => LibBiyos.BIYOS_OP_GT,
    :!= => LibBiyos.BIYOS_OP_NE,
    :&& => LibBiyos.BIYOS_OP_AND,
    :|| => LibBiyos.BIYOS_OP_OR,
    :! => LibBiyos.BIYOS_OP_NOT,
    :ifelse => LibBiyos.BIYOS_OP_IF,
)

const HEADS = Dict(code => head for (head, code) in OPERATORS)

function MOI.get(::Optimizer, ::MOI.ListOfSupportedNonlinearOperators)
    return collect(keys(OPERATORS))
end

"""
    Postfix()

An expression in the postfix form `BIYOS_addexpr` takes: a code and an argument
for each entry, and the values of the entries in their order.
"""
struct Postfix
    codes::Vector{LibBiyos.BIYOS_int}
    args::Vector{LibBiyos.BIYOS_offset}
    values::Vector{Float64}
end

Postfix() = Postfix(LibBiyos.BIYOS_int[], LibBiyos.BIYOS_offset[], Float64[])

function entry!(postfix::Postfix, code, arg, values)
    foreach(check_finite, values)
    push!(postfix.codes, code)
    push!(postfix.args, arg)
    append!(postfix.values, values)
    return nothing
end

function emit!(postfix::Postfix, ::Optimizer, value::Real)
    entry!(postfix, LibBiyos.BIYOS_OP_CONST, 0, (value,))
    return nothing
end

function emit!(postfix::Postfix, opt::Optimizer, x::MOI.VariableIndex)
    MOI.throw_if_not_valid(opt, x)
    entry!(postfix, LibBiyos.BIYOS_OP_VAR, column(opt, x), ())
    return nothing
end

function emit!(postfix::Postfix, opt::Optimizer, f::Affine)
    terms = f.terms
    for term in terms
        emit!(postfix, opt, term.variable)
    end
    weights = [term.coefficient for term in terms]
    sum!(postfix, f.constant, weights)
    return nothing
end

function emit!(postfix::Postfix, opt::Optimizer, f::Quadratic)
    for term in f.affine_terms
        emit!(postfix, opt, term.variable)
    end
    for term in f.quadratic_terms
        emit_product!(postfix, opt, term)
    end
    linear = [term.coefficient for term in f.affine_terms]
    quadratic = product_coefficient.(f.quadratic_terms)
    sum!(postfix, f.constant, [linear; quadratic])
    return nothing
end

function emit_product!(postfix::Postfix, opt::Optimizer, term)
    emit!(postfix, opt, term.variable_1)
    if term.variable_1 == term.variable_2
        entry!(postfix, LibBiyos.BIYOS_OP_CPOW, 1, (2.0,))
        return nothing
    end
    emit!(postfix, opt, term.variable_2)
    entry!(postfix, LibBiyos.BIYOS_OP_PROD, 2, (1.0,))
    return nothing
end

function sum!(postfix::Postfix, constant, weights)
    if isempty(weights)
        entry!(postfix, LibBiyos.BIYOS_OP_CONST, 0, (constant,))
        return nothing
    end
    entry!(postfix, LibBiyos.BIYOS_OP_SUM, length(weights), [constant; weights])
    return nothing
end

function emit!(postfix::Postfix, opt::Optimizer, f::Nonlinear)
    code = get(OPERATORS, f.head, nothing)
    if code === nothing
        throw(MOI.UnsupportedNonlinearOperator(f.head))
    end
    conditions = conditions_of(Val(code), f.args)
    code, operands, values = lowered(Val(code), f.args)
    for operand in operands
        emit!(postfix, opt, operand)
    end
    check_conditions(f, conditions)
    entry!(postfix, code, length(operands), values)
    return nothing
end

"""
The operators that give a condition, which `BIYOS_OP_AND`, `BIYOS_OP_OR` and
`BIYOS_OP_NOT` take as children and `BIYOS_OP_IF` as its first.
"""
const CONDITIONS = Set([
    LibBiyos.BIYOS_OP_LE,
    LibBiyos.BIYOS_OP_GE,
    LibBiyos.BIYOS_OP_EQ,
    LibBiyos.BIYOS_OP_LT,
    LibBiyos.BIYOS_OP_GT,
    LibBiyos.BIYOS_OP_NE,
    LibBiyos.BIYOS_OP_AND,
    LibBiyos.BIYOS_OP_OR,
    LibBiyos.BIYOS_OP_NOT,
])

conditions_of(::Val, args) = ()

conditions_of(::Val{LibBiyos.BIYOS_OP_IF}, args) = first(args, 1)

conditions_of(::Val{LibBiyos.BIYOS_OP_AND}, args) = args

conditions_of(::Val{LibBiyos.BIYOS_OP_OR}, args) = args

conditions_of(::Val{LibBiyos.BIYOS_OP_NOT}, args) = args

is_condition(operand) = false

is_condition(f::Nonlinear) = get(OPERATORS, f.head, nothing) in CONDITIONS

function check_conditions(f::Nonlinear, operands)
    if !all(is_condition, operands)
        message = "a condition must be a comparison, `&&`, `||` or `!`"
        throw(MOI.UnsupportedNonlinearOperator(f.head, message))
    end
    return nothing
end

lowered(::Val{C}, args) where {C} = C, args, ()

lowered(::Val{LibBiyos.BIYOS_OP_SUM}, args) =
    LibBiyos.BIYOS_OP_SUM, args, [0.0; ones(length(args))]

lowered(::Val{LibBiyos.BIYOS_OP_PROD}, args) =
    LibBiyos.BIYOS_OP_PROD, args, (1.0,)

function lowered(::Val{LibBiyos.BIYOS_OP_NEG}, args)
    if length(args) == 2
        return LibBiyos.BIYOS_OP_SUM, args, (0.0, 1.0, -1.0)
    end
    return LibBiyos.BIYOS_OP_NEG, args, ()
end

function lowered(::Val{LibBiyos.BIYOS_OP_POW}, args)
    if length(args) == 2 && args[2] isa Real
        return LibBiyos.BIYOS_OP_CPOW, args[1:1], (args[2],)
    end
    return LibBiyos.BIYOS_OP_POW, args, ()
end

function lowered(::Val{LibBiyos.BIYOS_OP_ATAN}, args)
    if length(args) == 2
        return LibBiyos.BIYOS_OP_ATAN2, args, ()
    end
    return LibBiyos.BIYOS_OP_ATAN, args, ()
end

"""
    add_expressions(opt, fs)

Add `fs` to the graph of the model and return their top nodes. The postfix is
built first, so a function refused in Julia writes nothing, and `BIYOS_addexpr`
adds no node when it refuses one.
"""
function add_expressions(opt::Optimizer, fs)
    n = length(fs)
    postfix = Postfix()
    cnt = Vector{LibBiyos.BIYOS_offset}(undef, n)
    for (k, f) in enumerate(fs)
        held = length(postfix.codes)
        emit!(postfix, opt, f)
        cnt[k] = length(postfix.codes) - held
    end
    nodes = Vector{LibBiyos.BIYOS_offset}(undef, n)
    codes, args, values = postfix.codes, postfix.args, postfix.values
    adder = LibBiyos.BIYOS_addexpr
    checked(opt, adder, opt.mdl, n, cnt, codes, args, values, nodes)
    return nodes
end

function attach(opt::Optimizer, funs, nodes)
    n = length(funs)
    checked(opt, LibBiyos.BIYOS_attachexprsp, opt.mdl, n, funs, nodes)
    return nothing
end

"""
    attached(opt, nodes)

New functions that hold `nodes`, or none when `BIYOS_attachexprsp` refuses one.
"""
function attached(opt::Optimizer, nodes)
    funs = new_functions(opt, length(nodes))
    try
        attach(opt, funs, nodes)
    catch
        delete_functions(opt, funs)
        rethrow()
    end
    return funs
end

function new_functions(opt::Optimizer, fs::Vector{Nonlinear})
    return attached(opt, add_expressions(opt, fs))
end

"""
    replace_function(opt, fun, f)

Build `fun` again as `f`. An expression is first attached to a scratch function,
so `fun` is emptied only once biyos takes it.
"""
function replace_function(opt::Optimizer, fun, f::Nonlinear)
    nodes = add_expressions(opt, [f])
    delete_functions(opt, attached(opt, nodes))
    clear_function(opt, fun)
    attach(opt, [fun], nodes)
    return nothing
end

"""
    function_of(opt, fun, Nonlinear)

The function `fun` as MOI's nonlinear function: its quadratic part, then its
expression read back from the postfix of `BIYOS_getexprsp`. A zero quadratic
part is left out.
"""
function function_of(opt::Optimizer, fun, ::Type{Nonlinear})
    quadratic = function_of(opt, fun, Quadratic)
    held = convert(Nonlinear, quadratic)
    tree = expression_of(opt, fun)
    if tree === nothing
        return held
    end
    if iszero(quadratic)
        return tree
    end
    return Nonlinear(:+, Any[held, tree])
end

function expression_of(opt::Optimizer, fun)
    nnz = Ref{LibBiyos.BIYOS_offset}()
    nval = Ref{LibBiyos.BIYOS_offset}()
    funs = Ref(fun)
    checked(opt, LibBiyos.BIYOS_getnexprsp, opt.mdl, 1, funs, nnz, nval)
    codes = Vector{LibBiyos.BIYOS_int}(undef, nnz[])
    args = Vector{LibBiyos.BIYOS_offset}(undef, nnz[])
    values = Vector{Float64}(undef, nval[])
    reader = LibBiyos.BIYOS_getexprsp
    cnt = Ref{LibBiyos.BIYOS_offset}()
    caps = (nnz[], nval[])
    checked(opt, reader, opt.mdl, 1, funs, caps..., cnt, codes, args, values)
    if codes == [LibBiyos.BIYOS_OP_CONST] && iszero(values[1])
        return nothing
    end
    return decoded(opt, codes, args, values)
end

"""
    Decoder(opt, values)

The state of reading a postfix back: the operands read so far, the next value,
and the node each `BIYOS_OP_KEEP` entry kept, by its position.
"""
mutable struct Decoder
    opt::Optimizer
    values::Vector{Float64}
    next::Int
    stack::Vector{Any}
    kept::Dict{Int,Any}
end

function decoded(opt::Optimizer, codes, args, values)
    decoder = Decoder(opt, values, 1, Any[], Dict{Int,Any}())
    for (position, (code, arg)) in enumerate(zip(codes, args))
        read!(decoder, Val(Int(code)), arg, position - 1)
    end
    return only(decoder.stack)
end

function taken!(decoder::Decoder, n)
    values = decoder.values[decoder.next:(decoder.next+n-1)]
    decoder.next += n
    return values
end

function operands!(decoder::Decoder, n)
    operands = decoder.stack[(end-n+1):end]
    resize!(decoder.stack, length(decoder.stack) - n)
    return operands
end

function read!(decoder::Decoder, ::Val{C}, arg, _) where {C}
    head = get(HEADS, C, nothing)
    if head === nothing
        error("biyos: operator $C has no MOI head")
    end
    push!(decoder.stack, Nonlinear(head, operands!(decoder, arg)))
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_CONST}, _, _)
    push!(decoder.stack, only(taken!(decoder, 1)))
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_VAR}, arg, _)
    index = variable(decoder.opt, LibBiyos.BIYOS_index(arg))
    push!(decoder.stack, index)
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_SUM}, arg, _)
    constant, weights... = taken!(decoder, arg + 1)
    terms =
        Any[weighted(w, e) for (w, e) in zip(weights, operands!(decoder, arg))]
    if !iszero(constant)
        push!(terms, constant)
    end
    push!(decoder.stack, Nonlinear(:+, terms))
    return nothing
end

weighted(weight, operand) =
    isone(weight) ? operand : Nonlinear(:*, Any[weight, operand])

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_PROD}, arg, _)
    coef = only(taken!(decoder, 1))
    factors = operands!(decoder, arg)
    if !isone(coef)
        pushfirst!(factors, coef)
    end
    push!(decoder.stack, Nonlinear(:*, factors))
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_CPOW}, _, _)
    exponent = only(taken!(decoder, 1))
    base = only(operands!(decoder, 1))
    push!(decoder.stack, Nonlinear(:^, Any[base, exponent]))
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_ATAN2}, _, _)
    push!(decoder.stack, Nonlinear(:atan, operands!(decoder, 2)))
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_KEEP}, _, position)
    decoder.kept[position] = decoder.stack[end]
    return nothing
end

function read!(decoder::Decoder, ::Val{LibBiyos.BIYOS_OP_REF}, arg, _)
    push!(decoder.stack, decoder.kept[arg])
    return nothing
end
