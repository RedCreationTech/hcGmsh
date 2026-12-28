# E10.2 Non-Uniform Rebar Rust-Expansion Cover Cracking (PF-CZM VI SubApp)
[Mesh]
  [file]
    type = FileMeshGenerator
    file = cover_rebar_section.msh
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
    Coefficient = 80.0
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
    # 2 * Gc * ell / pi = 2 * 100 * 0.004 / pi = 0.25464791
    prop_values = '0.25464791'
  []
  [res_mat]
    type = ADParsedMaterial
    property_name = neg_res_pf
    coupled_variables = 'd psi_plus'
    constant_names = 'c_loc a1 a2'
    # c_loc = 2 * Gc / (pi * ell) = 200 / (pi * 0.004) = 15915.4943
    constant_expressions = '15915.4943 93.25485 -0.5000'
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
  dt = 0.04
  dtmin = 0.004
  end_time = 1.0
[]

[Outputs]
  exodus = false
  csv = false
[]
