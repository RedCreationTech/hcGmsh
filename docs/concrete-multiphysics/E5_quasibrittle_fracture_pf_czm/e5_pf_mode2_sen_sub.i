# E5 PF-CZM Variational Inequality SubApp (e5_pf_mode2_sen)
[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 40
    ny = 40
    xmin = 0.0
    xmax = 0.10
    ymin = 0.0
    ymax = 0.10
  []
  [notch_box]
    type = SubdomainBoundingBoxGenerator
    input = gen
    bottom_left = '-0.001 0.0475 -0.01'
    top_right = '0.050 0.0525 0.01'
    block_id = 99
  []
  [del_notch]
    type = BlockDeletionGenerator
    input = notch_box
    block = 99
  []
[]

[Variables]
  [d]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.0
  []
[]

[AuxVariables]
  [psi_plus]
    order = CONSTANT
    family = MONOMIAL
    initial_condition = 0.0
  []
  [bounds_dummy]
    order = FIRST
    family = LAGRANGE
  []
[]

[Kernels]
  [visc_td]
    type = CoefTimeDerivative
    variable = d
    Coefficient = 120.0
  []
  [diff]
    type = ADMatDiffusion
    variable = d
    diffusivity = kappa_pf
  []
  [driving]
    type = ADMatHeatSource
    variable = d
    material_property = neg_res_pf
  []
[]

[Materials]
  [kappa_mat]
    type = ADGenericConstantMaterial
    prop_names = 'kappa_pf'
    prop_values = '5.09295818e-01'
  []
  [res_mat]
    type = ADParsedMaterial
    property_name = neg_res_pf
    coupled_variables = 'd psi_plus'
    constant_names = 'c_loc a1 a2'
    constant_expressions = '7957.747155 46.627425 -0.5000'
    # g(d) = (1-d)^2 / ((1-d)^2 + a1*d*(1 + a2*d))
    # g'(d) = -a1*(1-d)*(1 + 2*a2*d + (1-d)*...) = -a1*(1-d)*(1 + d*(2*a2 + 1 - a2*d)...): exact symbolic derivative:
    # Let N = (1-d)^2, P = a1*d*(1 + a2*d), D = N + P
    # N' = -2*(1-d), P' = a1*(1 + 2*a2*d)
    # g'(d) = (N'*P - N*P') / D^2 = -a1*(1-d)*(1 + d*(1 + 2*a2 - a2*d)) / D^2  (verified: at d=0, g'=-a1; at d=1, g'=0)
    # R(d) = c_loc*(1 - d) + g'(d)*psi_plus; ADMatHeatSource adds -neg_res_pf so neg_res_pf = -R(d)
    expression = '-(c_loc * (1.0 - d) - (a1 * (1.0 - d) * (1.0 + d * (1.0 + 2.0 * a2 - a2 * d)) / ((1.0 - d)^2 + a1 * d * (1.0 + a2 * d))^2) * psi_plus)'
  []
[]

[Bounds]
  [d_upper]
    type = ConstantBounds
    variable = bounds_dummy
    bounded_variable = d
    bound_type = upper
    bound_value = 1.0
  []
  [d_lower]
    type = VariableOldValueBounds
    variable = bounds_dummy
    bounded_variable = d
    bound_type = lower
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  petsc_options_iname = '-pc_type -snes_type'
  petsc_options_value = 'lu vinewtonrsls'
  nl_max_its = 50
  nl_rel_tol = 1e-5
  nl_abs_tol = 1e-4
  line_search = basic
  dt = 0.05
  dtmin = 0.005
  end_time = 1.0
[]

[Outputs]
  exodus = false
  csv = false
[]
