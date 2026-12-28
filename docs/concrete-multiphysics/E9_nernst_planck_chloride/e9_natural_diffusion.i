# E9.1 Natural Chloride & Multi-Ion Diffusion (3% NaCl boundary, h = 0.05 cm)
# 2D slab: 0.04 m x 0.004 m, nx = 80, ny = 4 -> exact h = 0.5 mm (0.05 cm)
# Constants at T = 298.15 K: F = 96485.33 C/mol, R = 8.31446 J/(mol*K), F/(RT) = 38.9217 V^-1
# Analytical reference for Cl^-: c(x,t) = 513 * erfc(x / (2 * sqrt(D_cl * t)))

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 80
    ny = 4
    xmin = 0.0
    xmax = 0.04
    ymin = 0.0
    ymax = 0.004
  []
[]

[Variables]
  [c_cl]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.0
  []
  [c_na]
    order = FIRST
    family = LAGRANGE
    initial_condition = 10.0
  []
  [c_h]
    order = FIRST
    family = LAGRANGE
    initial_condition = 1.0e-3
  []
  [phi]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.0
  []
[]

[Kernels]
  [cl_td]
    type = ADTimeDerivative
    variable = c_cl
  []
  [cl_diff]
    type = ADMatDiffusion
    variable = c_cl
    diffusivity = D_cl
  []
  [na_td]
    type = ADTimeDerivative
    variable = c_na
  []
  [na_diff]
    type = ADMatDiffusion
    variable = c_na
    diffusivity = D_na
  []
  [h_td]
    type = ADTimeDerivative
    variable = c_h
  []
  [h_diff]
    type = ADMatDiffusion
    variable = c_h
    diffusivity = D_h
  []
  [phi_cond]
    type = ADMatDiffusion
    variable = phi
    diffusivity = kappa_eff
  []
[]

[Materials]
  [diff_props]
    type = ADGenericConstantMaterial
    prop_names = 'D_cl D_na D_h'
    prop_values = '2.0e-11 1.33e-11 9.31e-11'
  []
  [kappa_mat]
    type = ADParsedMaterial
    property_name = kappa_eff
    coupled_variables = 'c_cl c_na c_h'
    constant_names = 'F_RT_F D_cl D_na D_h'
    constant_expressions = '3.75537e6 2.0e-11 1.33e-11 9.31e-11'
    # F^2/(R*T) = 96485.33 * 38.9217 = 3.75537e6 C^2/(J*mol)
    expression = 'F_RT_F * (D_cl * max(c_cl, 1e-3) + D_na * max(c_na, 1e-3) + D_h * max(c_h, 1e-6))'
  []
[]

[BCs]
  [cl_left]
    type = ADDirichletBC
    variable = c_cl
    boundary = left
    value = 513.0
  []
  [na_left]
    type = ADDirichletBC
    variable = c_na
    boundary = left
    value = 513.0
  []
  [h_left]
    type = ADDirichletBC
    variable = c_h
    boundary = left
    value = 1.0e-3
  []
  [phi_left]
    type = ADDirichletBC
    variable = phi
    boundary = left
    value = 0.0
  []
  [phi_right]
    type = ADDirichletBC
    variable = phi
    boundary = right
    value = 0.0
  []
[]

[Postprocessors]
  [cl_at_5mm]
    type = PointValue
    variable = c_cl
    point = '0.005 0.002 0'
  []
  [cl_at_10mm]
    type = PointValue
    variable = c_cl
    point = '0.010 0.002 0'
  []
  [cl_avg]
    type = ElementAverageValue
    variable = c_cl
  []
  [na_at_5mm]
    type = PointValue
    variable = c_na
    point = '0.005 0.002 0'
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'c_cl c_na c_h phi'
    start_point = '0.0 0.002 0.0'
    end_point = '0.04 0.002 0.0'
    num_points = 81
    sort_by = x
    execute_on = 'FINAL'
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_rel_tol = 1e-9
  nl_abs_tol = 1e-13
  dt = 43200
  end_time = 1209600
[]

[Outputs]
  exodus = true
  csv = true
  [profile_csv]
    type = CSV
    execute_on = 'FINAL'
    show = 'profile'
  []
[]
