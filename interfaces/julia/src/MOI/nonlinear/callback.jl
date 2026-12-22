const Request = Ptr{LibBiyos.BIYOS_cbreq}

const FEATURES = [:Grad, :Jac, :Hess, :HessVec]

const DONE = Cint(0)

const UNDEFINED = Cint(1)

const STOPPED = Cint(-1)

"""
    Block(relay, data, n, jacobian, hessian)

The NLP block of a model and the arrays its callback fills, sized once for its
`n` variables and its `jacobian` and `hessian` entries. `rows` holds the MOI
indices its constraints take, and `sought` tells whether the model optimizes its
objective. A hook answers that its functions are not defined at `x` when the
evaluator gives a value that is not finite, as MOI's evaluator does outside the
domain of an operator. An exception thrown by the evaluator goes to `relay`, to
be thrown once the call into biyos returns.
"""
mutable struct Block
    relay::Relay
    data::MOI.NLPBlockData
    rows::UnitRange{Int}
    sought::Bool
    x::Vector{Float64}
    objective::Vector{Float64}
    values::Vector{Float64}
    gradient::Vector{Float64}
    jacobian::Vector{Float64}
    hessian::Vector{Float64}
    weights::Vector{Float64}
    direction::Vector{Float64}
    product::Vector{Float64}
end

function Block(relay::Relay, data::MOI.NLPBlockData, n, jacobian, hessian)
    m = length(data.constraint_bounds)
    return Block(
        relay,
        data,
        1:0,
        data.has_objective,
        zeros(n),
        zeros(1),
        zeros(m),
        zeros(n),
        zeros(jacobian),
        zeros(hessian),
        zeros(m),
        zeros(n),
        zeros(n),
    )
end

has_objective(block::Block) = block.data.has_objective

function answered(f, req::Request, out, data)
    block = nothing
    try
        block = unsafe_pointer_to_objref(data)::Block
        request = unsafe_load(req)
        defined = interruptible(() -> f(block, request, out), block.relay)
        return defined ? DONE : UNDEFINED
    catch caught
        if block isa Block
            keep(block.relay, caught)
        end
        return STOPPED
    end
end

function point!(block::Block, request::LibBiyos.BIYOS_cbreq)
    unsafe_copyto!(pointer(block.x), request.x, length(block.x))
    return block.x
end

function store!(out::Ptr{Float64}, offset, values)
    unsafe_copyto!(
        out + offset * sizeof(Float64),
        pointer(values),
        length(values),
    )
    return all(isfinite, values)
end

"""
    stored!(out, block, objective, rows)

Write the part of the objective, when the block has one, then the part of the
rows, and tell whether every value is finite.
"""
function stored!(out::Ptr{Float64}, block::Block, objective, rows)
    if !has_objective(block)
        return store!(out, 0, rows)
    end
    finite = store!(out, 0, objective)
    return store!(out, length(objective), rows) && finite
end

function write_values(block::Block, request, out::Ptr{Float64})
    x = point!(block, request)
    evaluator = block.data.evaluator
    if has_objective(block)
        block.objective[1] =
            block.sought ? MOI.eval_objective(evaluator, x) : 0.0
    end
    if !isempty(block.values)
        MOI.eval_constraint(evaluator, block.values, x)
    end
    return stored!(out, block, block.objective, block.values)
end

function write_gradient(block::Block, request, out::Ptr{Float64})
    x = point!(block, request)
    evaluator = block.data.evaluator
    if block.sought
        MOI.eval_objective_gradient(evaluator, block.gradient, x)
    else
        fill!(block.gradient, 0.0)
    end
    if !isempty(block.jacobian)
        MOI.eval_constraint_jacobian(evaluator, block.jacobian, x)
    end
    return stored!(out, block, block.gradient, block.jacobian)
end

function multiplier_of(block::Block, request)
    if !has_objective(block)
        unsafe_copyto!(pointer(block.weights), request.w, length(block.weights))
        return 0.0
    end
    rows = request.w + sizeof(Float64)
    unsafe_copyto!(pointer(block.weights), rows, length(block.weights))
    return unsafe_load(request.w)
end

function write_hessian(block::Block, request, out::Ptr{Float64})
    x = point!(block, request)
    σ = multiplier_of(block, request)
    hessian, μ = block.hessian, block.weights
    MOI.eval_hessian_lagrangian(block.data.evaluator, hessian, x, σ, μ)
    return store!(out, 0, hessian)
end

function write_product(block::Block, request, out::Ptr{Float64})
    x = point!(block, request)
    σ = multiplier_of(block, request)
    v = block.direction
    unsafe_copyto!(pointer(v), request.v, length(v))
    product, μ = block.product, block.weights
    evaluator = block.data.evaluator
    MOI.eval_hessian_lagrangian_product(evaluator, product, x, v, σ, μ)
    return store!(out, 0, product)
end

values_hook(req, out, data) = answered(write_values, req, out, data)

gradient_hook(req, out, data) = answered(write_gradient, req, out, data)

hessian_hook(req, out, data) = answered(write_hessian, req, out, data)

product_hook(req, out, data) = answered(write_product, req, out, data)

hooks() = (
    values = @cfunction(values_hook, Cint, (Request, Ptr{Float64}, Ptr{Cvoid})),
    gradient = @cfunction(
        gradient_hook,
        Cint,
        (Request, Ptr{Float64}, Ptr{Cvoid})
    ),
    hessian = @cfunction(
        hessian_hook,
        Cint,
        (Request, Ptr{Float64}, Ptr{Cvoid})
    ),
    product = @cfunction(
        product_hook,
        Cint,
        (Request, Ptr{Float64}, Ptr{Cvoid})
    ),
)
