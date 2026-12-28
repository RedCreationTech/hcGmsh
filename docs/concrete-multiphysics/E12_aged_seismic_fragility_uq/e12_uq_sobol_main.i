# E12 Stage 3c: StochasticTools Sobol Global Sensitivity Analysis (S1 & ST indices)
# 3 parameters (PGA, E, ft), num_rows = 12 => N*(k+2) = 12 * 5 = 60 real FEM solves
[StochasticTools]
[]

[Distributions]
  [pga_dist]
    type = Uniform
    lower_bound = 0.15
    upper_bound = 0.65
  []
  [E_dist]
    type = Normal
    mean = 24.5e9
    standard_deviation = 3.0e9
  []
  [nu_dist]
    type = Uniform
    lower_bound = 0.16
    upper_bound = 0.24
  []
[]

[Samplers]
  [sample_a]
    type = MonteCarlo
    distributions = 'pga_dist E_dist nu_dist'
    num_rows = 12
    seed = 101
    execute_on = 'INITIAL'
  []
  [sample_b]
    type = MonteCarlo
    distributions = 'pga_dist E_dist nu_dist'
    num_rows = 12
    seed = 202
    execute_on = 'INITIAL'
  []
  [sobol]
    type = SobolSampler
    sampler_a = sample_a
    sampler_b = sample_b
    resample = true
    execute_on = 'INITIAL'
  []
[]

[MultiApps]
  [runner]
    type = SamplerFullSolveMultiApp
    input_files = e12_seismic_uq_sub.i
    sampler = sobol
    mode = normal
    ignore_solve_not_converge = true
  []
[]

[Transfers]
  [param_xfer]
    type = SamplerParameterTransfer
    to_multi_app = runner
    sampler = sobol
    parameters = 'Functions/base_accel/scale_factor Materials/elasticity/youngs_modulus Materials/elasticity/poissons_ratio'
  []
  [resp_xfer]
    type = SamplerReporterTransfer
    from_multi_app = runner
    sampler = sobol
    stochastic_reporter = results
    from_reporter = 'peak_drift_pct/value peak_damaget/value'
  []
[]

[Reporters]
  [results]
    type = StochasticReporter
    parallel_type = ROOT
  []
  [sobol_stats]
    type = SobolReporter
    sampler = sobol
    reporters = 'results/resp_xfer:peak_drift_pct:value results/resp_xfer:peak_damaget:value'
  []
[]

[Outputs]
  [json]
    type = JSON
    execute_on = 'FINAL'
  []
[]
