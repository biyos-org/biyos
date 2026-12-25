function check_variables(opt::Optimizer, f::Affine)
    for term in f.terms
        MOI.throw_if_not_valid(opt, term.variable)
    end
    return nothing
end

function check_variables(opt::Optimizer, f::Quadratic)
    for term in f.affine_terms
        MOI.throw_if_not_valid(opt, term.variable)
    end
    for term in f.quadratic_terms
        MOI.throw_if_not_valid(opt, term.variable_1)
        MOI.throw_if_not_valid(opt, term.variable_2)
    end
    return nothing
end

"""
    merged(opt, f)

`f` with the terms of a same variable or product summed, refused if biyos would
refuse it. Called before the first write, so a refused function changes nothing.
"""
function merged(opt::Optimizer, f::Scalar)
    check_variables(opt, f)
    g = MOI.Utilities.canonical(f)
    check_finite(g.constant)
    foreach(term -> check_finite(term.coefficient), linear_terms_of(g))
    foreach(term -> check_finite(term.coefficient), quadratic_terms_of(g))
    return g
end

merged(::Optimizer, f::Nonlinear) = f

function check_finite(value)
    if !isfinite(value)
        throw(ArgumentError("biyos takes finite coefficients, not $value"))
    end
    return nothing
end

function new_functions(opt::Optimizer, n::Int)
    start = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_addfun, opt.mdl, n, start)
    return LibBiyos.BIYOS_index.(start[] .+ (0:(n-1)))
end

function clear_function(opt::Optimizer, fun)
    checked(opt, LibBiyos.BIYOS_clrfunsp, opt.mdl, 1, Ref(fun))
    return nothing
end

function delete_functions(opt::Optimizer, funs)
    n = length(funs)
    checked(opt, LibBiyos.BIYOS_delfunsp, opt.mdl, n, funs, C_NULL)
    return nothing
end

new_function(opt::Optimizer, f::Form) = only(new_functions(opt, [f]))

function new_functions(opt::Optimizer, fs::Vector{<:Scalar})
    funs = new_functions(opt, length(fs))
    foreach((fun, f) -> load(opt, fun, f), funs, fs)
    return funs
end

function replace_function(opt::Optimizer, fun, f::Scalar)
    clear_function(opt, fun)
    load(opt, fun, f)
    return nothing
end

function load(opt::Optimizer, fun::LibBiyos.BIYOS_index, f::Scalar)
    checked(opt, LibBiyos.BIYOS_setcstsp, opt.mdl, 1, Ref(fun), Ref(f.constant))
    load_linear(opt, fun, linear_terms_of(f))
    if f isa Quadratic
        load_quadratic(opt, fun, f.quadratic_terms)
    end
    return nothing
end

linear_terms_of(f::Affine) = f.terms

linear_terms_of(f::Quadratic) = f.affine_terms

quadratic_terms_of(::Affine) = ()

quadratic_terms_of(f::Quadratic) = f.quadratic_terms

function load_linear(opt::Optimizer, fun, terms)
    nnz = length(terms)
    funs = fill(fun, nnz)
    vars = [column(opt, term.variable) for term in terms]
    coefs = [term.coefficient for term in terms]
    checked(opt, LibBiyos.BIYOS_addlinterm, opt.mdl, nnz, funs, vars, coefs)
    return nothing
end

"""
    load_quadratic(opt, fun, terms)

Add MOI's quadratic terms to the biyos function `fun`. MOI reads its terms as
`½ xᵀQx`, so a square term carries twice its coefficient; biyos takes each
product as written.
"""
function load_quadratic(opt::Optimizer, fun, terms)
    nnz = length(terms)
    funs = fill(fun, nnz)
    first = [column(opt, term.variable_1) for term in terms]
    second = [column(opt, term.variable_2) for term in terms]
    coefs = [product_coefficient(term) for term in terms]
    checked(
        opt,
        LibBiyos.BIYOS_addquadterm,
        opt.mdl,
        nnz,
        funs,
        first,
        second,
        coefs,
    )
    return nothing
end

function product_coefficient(term::MOI.ScalarQuadraticTerm)
    if term.variable_1 == term.variable_2
        return term.coefficient / 2
    end
    return term.coefficient
end

function term_coefficient(var1, var2, coef)
    if var1 == var2
        return 2 * coef
    end
    return coef
end

function function_of(opt::Optimizer, fun, ::Type{Affine})
    return Affine(read_linear(opt, fun), read_constant(opt, fun))
end

function function_of(opt::Optimizer, fun, ::Type{Quadratic})
    linear = read_linear(opt, fun)
    quadratic = read_quadratic(opt, fun)
    return Quadratic(quadratic, linear, read_constant(opt, fun))
end

function read_constant(opt::Optimizer, fun)
    cst = Ref{Float64}()
    checked(opt, LibBiyos.BIYOS_getcstsp, opt.mdl, 1, Ref(fun), cst)
    return cst[]
end

function read_linear(opt::Optimizer, fun)
    vars, coefs = linear_entries(opt, fun)
    return MOI.ScalarAffineTerm.(coefs, variable.(Ref(opt), vars))
end

function linear_entries(opt::Optimizer, fun)
    nnz = Ref{LibBiyos.BIYOS_offset}()
    funs = Ref(fun)
    checked(opt, LibBiyos.BIYOS_getnrlintermsp, opt.mdl, 1, funs, nnz)
    vars = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    coefs = Vector{Float64}(undef, nnz[])
    none = C_NULL
    reader = LibBiyos.BIYOS_getrlintermsp
    checked(opt, reader, opt.mdl, 1, funs, nnz[], none, vars, coefs)
    return vars, coefs
end

function read_quadratic(opt::Optimizer, fun)
    first, second, coefs = quadratic_entries(opt, fun)
    return quadratic_term.(Ref(opt), first, second, coefs)
end

function quadratic_entries(opt::Optimizer, fun)
    nnz = Ref{LibBiyos.BIYOS_offset}()
    funs = Ref(fun)
    checked(opt, LibBiyos.BIYOS_getnquadtermsp, opt.mdl, 1, funs, nnz)
    first = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    second = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    coefs = Vector{Float64}(undef, nnz[])
    none = C_NULL
    reader = LibBiyos.BIYOS_getquadtermsp
    checked(opt, reader, opt.mdl, 1, funs, nnz[], none, first, second, coefs)
    return first, second, coefs
end

function quadratic_term(opt::Optimizer, var1, var2, coef)
    coefficient = term_coefficient(var1, var2, coef)
    first = variable(opt, var1)
    second = variable(opt, var2)
    return MOI.ScalarQuadraticTerm(coefficient, first, second)
end

"""
    set_linear(opt, fun, change)

Make the coefficient of `change.variable` in `fun` the one asked. biyos only
adds to a held coefficient, so the held one goes first: `h + -h` is exactly 0
and `0 + c` exactly `c`.
"""
function set_linear(opt::Optimizer, fun, change::MOI.ScalarCoefficientChange)
    MOI.throw_if_not_valid(opt, change.variable)
    check_finite(change.new_coefficient)
    var = column(opt, change.variable)
    vars, coefs = linear_entries(opt, fun)
    held = findfirst(==(var), vars)
    adder = LibBiyos.BIYOS_addlinterm
    if held !== nothing
        checked(opt, adder, opt.mdl, 1, Ref(fun), Ref(var), Ref(-coefs[held]))
    end
    asked = Ref(Float64(change.new_coefficient))
    checked(opt, adder, opt.mdl, 1, Ref(fun), Ref(var), asked)
    return nothing
end

"""
    set_quadratic(opt, fun, change)

Make the coefficient of a product in `fun` the one asked, as `set_linear` does,
on the pair biyos holds with the lower variable first.
"""
function set_quadratic(
    opt::Optimizer,
    fun,
    change::MOI.ScalarQuadraticCoefficientChange,
)
    MOI.throw_if_not_valid(opt, change.variable_1)
    MOI.throw_if_not_valid(opt, change.variable_2)
    check_finite(change.new_coefficient)
    var1 = column(opt, change.variable_1)
    var2 = column(opt, change.variable_2)
    pair = minmax(var1, var2)
    first, second, coefs = quadratic_entries(opt, fun)
    held = findfirst(k -> (first[k], second[k]) == pair, eachindex(coefs))
    if held !== nothing
        add_product(opt, fun, pair, -coefs[held])
    end
    term = MOI.ScalarQuadraticTerm(
        change.new_coefficient,
        change.variable_1,
        change.variable_2,
    )
    add_product(opt, fun, pair, product_coefficient(term))
    return nothing
end

function add_product(opt::Optimizer, fun, pair, coef)
    var1, var2 = pair
    adder = LibBiyos.BIYOS_addquadterm
    checked(opt, adder, opt.mdl, 1, Ref(fun), Ref(var1), Ref(var2), Ref(coef))
    return nothing
end
