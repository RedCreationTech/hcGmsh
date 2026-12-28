# E6 Meso-Scale 3-Phase SENB PF-CZM SubApp
[Mesh]
  [file]
    type = FileMeshGenerator
    file = meso_senb_beam.msh
  []
[]

[Variables/d]
  order = FIRST
  family = LAGRANGE
  initial_condition = 0.0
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
  [kappa_agg]
    type = ADGenericConstantMaterial
    block = 1
    prop_names = 'kappa_pf'
    prop_values = '2.29183118e+00'
  []
  [res_agg]
    type = ADParsedMaterial
    block = 1
    property_name = neg_res_pf
    coupled_variables = 'd psi_plus'
    constant_names = 'c_loc a1 a2'
    constant_expressions = '35809.862196 29.841552 -0.5000'
    expression = '-(c_loc * (1.0 - d) - (a1 * (1.0 - d) * (1.0 + d * (1.0 + 2.0 * a2 - a2 * d)) / ((1.0 - d)^2 + a1 * d * (1.0 + a2 * d))^2) * psi_plus)'
  []
  [kappa_mortar]
    type = ADGenericConstantMaterial
    block = 2
    prop_names = 'kappa_pf'
    prop_values = '4.83831027e-01'
  []
  [res_mortar]
    type = ADParsedMaterial
    block = 2
    property_name = neg_res_pf
    coupled_variables = 'd psi_plus'
    constant_names = 'c_loc a1 a2'
    constant_expressions = '7559.859797 30.856571 -0.5000'
    expression = '-(c_loc * (1.0 - d) - (a1 * (1.0 - d) * (1.0 + d * (1.0 + 2.0 * a2 - a2 * d)) / ((1.0 - d)^2 + a1 * d * (1.0 + a2 * d))^2) * psi_plus)'
  []
  [kappa_itz]
    type = ADGenericConstantMaterial
    block = 3
    prop_names = 'kappa_pf'
    prop_values = '1.78253536e-01'
  []
  [res_itz]
    type = ADParsedMaterial
    block = 3
    property_name = neg_res_pf
    coupled_variables = 'd psi_plus'
    constant_names = 'c_loc a1 a2'
    constant_expressions = '2785.211504 30.946794 -0.5000'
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
