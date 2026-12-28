# E12 Stage 3b: StochasticTools LHS UQ (40-Year Aged Shear Wall, 24 real FEM runs)
[StochasticTools]
[]

[Distributions]
  [pga_dist]
    type = Uniform
    lower_bound = 0.10
    upper_bound = 0.80
  []
  [E_dist]
    type = Normal
    mean = 20.5e9
    standard_deviation = 2.05e9
  []
  [nu_dist]
    type = Uniform
    lower_bound = 0.16
    upper_bound = 0.24
  []
[]

[Samplers]
  [lhs]
    type = LatinHypercube
    distributions = 'pga_dist E_dist nu_dist'
    num_rows = 24
    seed = 20261228
    execute_on = 'INITIAL'
  []
[]

[MultiApps]
  [runner]
    type = SamplerFullSolveMultiApp
    input_files = e12_seismic_uq_sub.i
    sampler = lhs
    mode = normal
    ignore_solve_not_converge = true
    cli_args = 'Materials/damage_plasticity_model/yield_strength_in_tension=1.75e6;Materials/damage_plasticity_model/fracture_energy_in_tension=110.0'
  []
[]

[Transfers]
  [param_xfer]
    type = SamplerParameterTransfer
    to_multi_app = runner
    sampler = lhs
    parameters = 'Functions/base_accel/scale_factor Materials/elasticity/youngs_modulus Materials/elasticity/poissons_ratio'
  []
  [resp_xfer]
    type = SamplerReporterTransfer
    from_multi_app = runner
    sampler = lhs
    stochastic_reporter = results
    from_reporter = 'peak_drift_pct/value peak_damaget/value'
  []
[]

[Reporters]
  [samples]
    type = StochasticMatrix
    sampler = lhs
    execute_on = 'INITIAL'
  []
  [results]
    type = StochasticReporter
    parallel_type = ROOT
  []
  [stats]
    type = StatisticsReporter
    reporters = 'results/resp_xfer:peak_drift_pct:value results/resp_xfer:peak_damaget:value'
    compute = 'mean stddev min max'
    ci_method = percentile
    ci_levels = '0.05 0.95'
  []
[]

[Outputs]
  [json]
    type = JSON
    execute_on = 'FINAL'
  []
[]
