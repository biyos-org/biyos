function fit_of(upper)
    opt = silent_optimizer()
    x = MOI.add_variable(opt)
    MOI.add_constraint(opt, x, MOI.Interval(0.0, 10.0))
    MOI.add_constraint(opt, 1.0e-4x, MOI.LessThan(upper))
    MOI.set(opt, MOI.ObjectiveSense(), MOI.MAX_SENSE)
    MOI.set(opt, MOI.ObjectiveFunction{typeof(1.0x)}(), 1.0x)
    kind = LibBiyos.BIYOS_int[LibBiyos.BIYOS_VARKND_INT]
    @test LibBiyos.BIYOS_setvarkndrg(opt.mdl, 0, 1, kind) == OK
    MOI.optimize!(opt)
    @test MOI.get(opt, MOI.VariablePrimal(), x) == 3.0
    return MOI.get(opt, Biyos.Fit())
end

@testset "fit" begin
    @test keys(Biyos.FITS) == constants("BIYOS_FIT_")
    opt = silent_optimizer()
    @test MOI.get(opt, Biyos.Fit()) == :none
    projection(opt)
    MOI.optimize!(opt)
    @test MOI.get(opt, Biyos.Fit()) == :none
    @test fit_of(3.0e-4 + 5.0e-7) == :exact
    @test fit_of(3.0e-4 - 5.0e-7) == :tolerance
end
