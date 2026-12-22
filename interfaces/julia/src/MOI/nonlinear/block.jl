const BLOCK = LibBiyos.BIYOS_index(0)

const BLOCK_ROW = (Nothing, Nothing)

MOI.supports(::Optimizer, ::MOI.NLPBlock) = true

MOI.get(opt::Optimizer, attr::MOI.NLPBlock) = held_block(opt, attr).data

function held_block(opt::Optimizer, attr)
    if opt.block === nothing
        throw(MOI.GetAttributeNotAllowed(attr, "no NLP block is set"))
    end
    return opt.block
end

"""
    set(opt, NLPBlock(), data)

Hold the block as one callback that covers a function for its objective, when
it has one, and one for each of its constraints, and reads every variable the
model holds now. Its constraints take MOI indices that name no constraint, so
the numbering of the constraints still follows biyos. A block with neither an
objective nor a constraint is no block. The new block goes in beside the held
one, which is dropped only once biyos takes it all, so a refused block leaves
the model as it was.
"""
function MOI.set(opt::Optimizer, ::MOI.NLPBlock, data::MOI.NLPBlockData)
    if !data.has_objective && isempty(data.constraint_bounds)
        drop_block(opt)
        return nothing
    end
    block, structure = block_of(opt, data)
    add_block(opt, block, structure)
    m = length(block.values)
    block.rows = add!(opt.constraints, m)
    append!(opt.rows, fill(BLOCK_ROW, m))
    drop_block(opt)
    opt.block = block
    choose_objective(opt)
    return nothing
end

function block_of(opt::Optimizer, data::MOI.NLPBlockData)
    evaluator = data.evaluator
    features = filter(in(MOI.features_available(evaluator)), FEATURES)
    MOI.initialize(evaluator, features)
    m = length(data.constraint_bounds)
    jacobian =
        m > 0 && :Jac in features ? MOI.jacobian_structure(evaluator) : []
    hessian =
        :Hess in features ? MOI.hessian_lagrangian_structure(evaluator) : []
    n = length(opt.variables.indices)
    block = Block(opt.relay, data, n, length(jacobian), length(hessian))
    structure = (features = features, jacobian = jacobian, hessian = hessian)
    return block, structure
end

"""
    add_block(opt, block, structure)

Add the functions, constraints and callback of `block` after those the model
holds, or none of them when biyos refuses one.
"""
function add_block(opt::Optimizer, block::Block, structure)
    funs = add_functions(opt, block)
    cons = length(opt.constraints.indices)
    cb = Ref{LibBiyos.BIYOS_index}(-1)
    try
        add_rows(opt, block, funs.rows)
        add_callback(opt, block, funs, structure, cb)
    catch
        remove_block(opt, funs, cons, cb[])
        rethrow()
    end
    return nothing
end

"""
    add_functions(opt, block)

Add the functions the callback covers: `covered`, all of them in the order of
its values, and `rows`, those of its constraints.
"""
function add_functions(opt::Optimizer, block::Block)
    m = length(block.values)
    n = m + has_objective(block)
    start = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_addfun, opt.mdl, n, start)
    covered = LibBiyos.BIYOS_index.(start[]:(start[]+n-1))
    return (covered = covered, rows = covered[(end-m+1):end])
end

function add_rows(opt::Optimizer, block::Block, rows)
    bounds = block.data.constraint_bounds
    lb = [pair.lower for pair in bounds]
    ub = [pair.upper for pair in bounds]
    m = length(rows)
    checked(opt, LibBiyos.BIYOS_addcon, opt.mdl, m, rows, lb, ub, C_NULL)
    return nothing
end

function add_callback(opt::Optimizer, block::Block, funs, structure, cb)
    n = length(block.x)
    vars = LibBiyos.BIYOS_index.(0:(n-1))
    data = pointer_from_objref(block)
    covered = funs.covered
    adder = LibBiyos.BIYOS_addcb
    checked(opt, adder, opt.mdl, length(covered), covered, n, vars, data, cb)
    hook = hooks()
    checked(opt, LibBiyos.BIYOS_setcbf, opt.mdl, cb[], hook.values)
    if has_gradient(block, structure.features)
        set_gradient(opt, cb[], block, funs, structure.jacobian, hook.gradient)
    end
    if :Hess in structure.features
        set_hessian(opt, cb[], structure.hessian, hook.hessian)
    end
    if :HessVec in structure.features
        checked(opt, LibBiyos.BIYOS_setcbhv, opt.mdl, cb[], hook.product)
    end
    return nothing
end

function remove_block(opt::Optimizer, funs, cons, cb)
    if cb >= 0
        checked(opt, LibBiyos.BIYOS_delcbsp, opt.mdl, 1, Ref(cb), C_NULL)
    end
    held = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_getncon, opt.mdl, held)
    checked(opt, LibBiyos.BIYOS_delconrg, opt.mdl, cons, held[], C_NULL)
    beg, stop = first(funs.covered), last(funs.covered) + 1
    checked(opt, LibBiyos.BIYOS_delfunrg, opt.mdl, beg, stop, C_NULL)
    return nothing
end

function has_gradient(block::Block, features)
    objective = !has_objective(block) || :Grad in features
    rows = isempty(block.values) || :Jac in features
    return objective && rows
end

"""
    set_gradient(opt, cb, block, funs, jacobian, hook)

Give the callback its first derivatives: the dense gradient of the objective,
then the Jacobian entries in the evaluator's order, both in the order the hook
writes them.
"""
function set_gradient(opt::Optimizer, cb, block::Block, funs, jacobian, hook)
    vars = LibBiyos.BIYOS_index[]
    owners = LibBiyos.BIYOS_index[]
    if has_objective(block)
        append!(vars, 0:(length(block.x)-1))
        append!(owners, fill(first(funs.covered), length(block.x)))
    end
    append!(owners, [funs.rows[i] for (i, _) in jacobian])
    append!(vars, [j - 1 for (_, j) in jacobian])
    setter = LibBiyos.BIYOS_setcbg
    checked(opt, setter, opt.mdl, cb, length(vars), owners, vars, hook)
    return nothing
end

function set_hessian(opt::Optimizer, cb, hessian, hook)
    pairs = [minmax(i - 1, j - 1) for (i, j) in hessian]
    var1 = LibBiyos.BIYOS_index[i for (i, _) in pairs]
    var2 = LibBiyos.BIYOS_index[j for (_, j) in pairs]
    setter = LibBiyos.BIYOS_setcbh
    checked(opt, setter, opt.mdl, cb, length(pairs), var1, var2, hook)
    return nothing
end

"""
    choose_objective(opt)

Point the objective at the function of the held block's objective, or at the
model's own function when the block has none or the sense is
`FEASIBILITY_SENSE`, which MOI defines as a model without an objective. The
block then leaves its objective unevaluated.
"""
function choose_objective(opt::Optimizer)
    block = opt.block
    feasibility = MOI.get(opt, MOI.ObjectiveSense()) == MOI.FEASIBILITY_SENSE
    block.sought = has_objective(block) && !feasibility
    own = objective_function(opt)
    point_objective(opt, block.sought ? first(covered_functions(opt)) : own)
    return nothing
end

"""
    point_objective(opt, fun)

Make the objective use `fun` with the sense held. biyos repoints an objective
only by deleting it and adding it again.
"""
function point_objective(opt::Optimizer, fun)
    checked(opt, LibBiyos.BIYOS_delobjsp, opt.mdl, 1, Ref(OBJECTIVE), C_NULL)
    sense = Ref(LibBiyos.BIYOS_int(SENSES[MOI.get(opt, MOI.ObjectiveSense())]))
    none = C_NULL
    adder = LibBiyos.BIYOS_addobj
    checked(opt, adder, opt.mdl, 1, Ref(fun), sense, none, none, none)
    return nothing
end

"""
    drop_block(opt)

Delete the held block: its callback, its constraints and its functions, and
give the objective back its own function.
"""
function drop_block(opt::Optimizer)
    block = opt.block
    if block === nothing
        return nothing
    end
    funs = covered_functions(opt)
    checked(opt, LibBiyos.BIYOS_delcbsp, opt.mdl, 1, Ref(BLOCK), C_NULL)
    if has_objective(block)
        point_objective(opt, objective_function(opt))
    end
    cons = LibBiyos.BIYOS_index.(opt.constraints.positions[block.rows])
    map = Vector{LibBiyos.BIYOS_index}(undef, length(opt.constraints.indices))
    checked(opt, LibBiyos.BIYOS_delconsp, opt.mdl, length(cons), cons, map)
    renumber!(opt, opt.constraints, map)
    checked(opt, LibBiyos.BIYOS_delfunsp, opt.mdl, length(funs), funs, C_NULL)
    opt.block = nothing
    return nothing
end

function covered_functions(opt::Optimizer)
    n = Ref{LibBiyos.BIYOS_index}()
    checked(opt, LibBiyos.BIYOS_getncbfun, opt.mdl, BLOCK, n)
    funs = Vector{LibBiyos.BIYOS_index}(undef, n[])
    checked(opt, LibBiyos.BIYOS_getcbfun, opt.mdl, BLOCK, n[], funs)
    return funs
end

function MOI.get(opt::Optimizer, attr::MOI.NLPBlockDual)
    block = held_block(opt, attr)
    MOI.check_result_index_bounds(opt, attr)
    cons = LibBiyos.BIYOS_index.(opt.constraints.positions[block.rows])
    vals = Vector{Float64}(undef, length(cons))
    reader = LibBiyos.BIYOS_getresconmulsp
    checked(opt, reader, opt.res, length(cons), cons, vals)
    return row_dual.(vals)
end
