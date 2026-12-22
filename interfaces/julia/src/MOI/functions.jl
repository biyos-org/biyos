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

function load(opt::Optimizer, fun::LibBiyos.BIYOS_index, f::Scalar)
    g = MOI.Utilities.canonical(f)
    checked(opt, LibBiyos.BIYOS_setcstsp, opt.mdl, 1, Ref(fun), Ref(g.constant))
    load_linear(opt, fun, linear_terms_of(g))
    if g isa Quadratic
        load_quadratic(opt, fun, g.quadratic_terms)
    end
    return nothing
end

linear_terms_of(f::Affine) = f.terms

linear_terms_of(f::Quadratic) = f.affine_terms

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
    nnz = Ref{LibBiyos.BIYOS_offset}()
    funs = Ref(fun)
    checked(opt, LibBiyos.BIYOS_getnrlintermsp, opt.mdl, 1, funs, nnz)
    vars = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    coefs = Vector{Float64}(undef, nnz[])
    none = C_NULL
    reader = LibBiyos.BIYOS_getrlintermsp
    checked(opt, reader, opt.mdl, 1, funs, nnz[], none, vars, coefs)
    return MOI.ScalarAffineTerm.(coefs, variable.(Ref(opt), vars))
end

function read_quadratic(opt::Optimizer, fun)
    nnz = Ref{LibBiyos.BIYOS_offset}()
    funs = Ref(fun)
    checked(opt, LibBiyos.BIYOS_getnquadtermsp, opt.mdl, 1, funs, nnz)
    first = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    second = Vector{LibBiyos.BIYOS_index}(undef, nnz[])
    coefs = Vector{Float64}(undef, nnz[])
    none = C_NULL
    reader = LibBiyos.BIYOS_getquadtermsp
    checked(opt, reader, opt.mdl, 1, funs, nnz[], none, first, second, coefs)
    return quadratic_term.(Ref(opt), first, second, coefs)
end

function quadratic_term(opt::Optimizer, var1, var2, coef)
    coefficient = term_coefficient(var1, var2, coef)
    first = variable(opt, var1)
    second = variable(opt, var2)
    return MOI.ScalarQuadraticTerm(coefficient, first, second)
end
