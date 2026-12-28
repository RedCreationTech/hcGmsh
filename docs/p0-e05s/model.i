[BCs]
  [left_x]
    type = DirichletBC
    boundary = gmp_side_1
    value = 0
    variable = disp_x
  []
  [sym_y]
    type = DirichletBC
    boundary = gmp_side_1
    value = 0
    variable = disp_y
  []
  [sym_z]
    type = DirichletBC
    boundary = gmp_side_1
    value = 0
    variable = disp_z
  []
  [left_x_f]
    type = DirichletBC
    boundary = gmp_side_3
    value = 0
    variable = disp_x_f
  []
  [sym_y_f]
    type = DirichletBC
    boundary = gmp_side_3
    value = 0
    variable = disp_y_f
  []
  [sym_z_f]
    type = DirichletBC
    boundary = gmp_side_3
    value = 0
    variable = disp_z_f
  []
  [Pressure]
    [Press]
      boundary = gmp_side_2
      function = Ramp
      factor = 44.117880245928
      use_displaced_mesh = false
      displacements = 'disp_x disp_y disp_z'
    []
    [Press_f]
      boundary = gmp_side_4
      function = Ramp
      factor = 44.117880245928
      use_displaced_mesh = false
      displacements = 'disp_x_f disp_y_f disp_z_f'
    []
  []
[]

[Functions]
  [Ramp]
    type = PiecewiseLinear
    x = '0 2'
    y = '0 1'
  []
[]

[Variables]
  [disp_x]
    order = SECOND
    block = Curved
  []
  [disp_y]
    order = SECOND
    block = Curved
  []
  [disp_z]
    order = SECOND
    block = Curved
  []
  [disp_x_f]
    order = FIRST
    block = Flat
  []
  [disp_y_f]
    order = FIRST
    block = Flat
  []
  [disp_z_f]
    order = FIRST
    block = Flat
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    block = 'Curved Flat'
    poissons_ratio = 0.2
    youngs_modulus = 30000000000
  []
  [thermal]
    type = ComputeThermalExpansionEigenstrain
    block = 'Curved Flat'
    eigenstrain_name = thermal_expansion
    stress_free_temperature = 293.15
    temperature = T
    thermal_expansion_coeff = 1e-05
  []
  [stress]
    type = ComputeLinearElasticStress
    block = 'Curved Flat'
  []
[]

[Outputs]
  [field_exodus]
    type = Exodus
    execute_on = 'initial timestep_end'
  []
  [history_csv]
    type = CSV
    execute_on = 'initial timestep_end'
  []
[]

[Executioner]
  type = Transient
  scheme = implicit-euler
  end_time = 2
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-06
  num_steps = 10
  petsc_options_iname = -pc_type
  petsc_options_value = lu
  dt = 1
[]

[Physics/SolidMechanics/QuasiStatic]
  displacements = 'disp_x disp_y disp_z'
  add_variables = false
[]

[Physics/SolidMechanics/QuasiStatic/solid]
  add_variables = false
  block = Curved
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  automatic_eigenstrain_names = true
  displacements = 'disp_x disp_y disp_z'
  save_in = 'resid_x resid_y resid_z'
[]

[Physics/SolidMechanics/QuasiStatic/solid_f]
  add_variables = false
  block = Flat
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  automatic_eigenstrain_names = true
  displacements = 'disp_x_f disp_y_f disp_z_f'
  save_in = 'resid_x_f resid_y_f resid_z_f'
[]

[AuxVariables]
  [resid_x]
    order = SECOND
    block = Curved
  []
  [resid_y]
    order = SECOND
    block = Curved
  []
  [resid_z]
    order = SECOND
    block = Curved
  []
  [resid_x_f]
    order = FIRST
    block = Flat
  []
  [resid_y_f]
    order = FIRST
    block = Flat
  []
  [resid_z_f]
    order = FIRST
    block = Flat
  []
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 293.15
  []
[]

[Postprocessors]
  [support_x]
    type = NodalSum
    boundary = gmp_side_1
    variable = resid_x
  []
  [support_y]
    type = NodalSum
    boundary = gmp_side_1
    variable = resid_y
  []
  [support_z]
    type = NodalSum
    boundary = gmp_side_1
    variable = resid_z
  []
  [support_x_f]
    type = NodalSum
    boundary = gmp_side_3
    variable = resid_x_f
  []
  [support_y_f]
    type = NodalSum
    boundary = gmp_side_3
    variable = resid_y_f
  []
  [support_z_f]
    type = NodalSum
    boundary = gmp_side_3
    variable = resid_z_f
  []
  [Fixed_reaction_x]
    type = SumPostprocessor
    values = 'support_x support_x_f'
  []
  [Fixed_reaction_y]
    type = SumPostprocessor
    values = 'support_y support_y_f'
  []
  [Fixed_reaction_z]
    type = SumPostprocessor
    values = 'support_z support_z_f'
  []
[]

[Mesh]
  [file]
    type = FileMeshGenerator
    file = bar.msh
  []
  [gmp_geometry]
    type = ElementOrderConversionGenerator
    input = file
    conversion_type = SECOND_ORDER_NONFULL
  []
  [gmp_side_1]
    input = gmp_geometry
    type = ParsedGenerateSideset
    combinatorial_geometry = 1
    included_subdomains = Curved
    included_boundaries = Fixed
    new_sideset_name = gmp_side_1
  []
  [gmp_side_2]
    input = gmp_side_1
    type = ParsedGenerateSideset
    combinatorial_geometry = 1
    included_subdomains = Curved
    included_boundaries = Roof
    new_sideset_name = gmp_side_2
  []
  [gmp_side_3]
    input = gmp_side_2
    type = ExtraNodesetGenerator
    coord = '1.3999999999999999 0 0;2.3999999999999999 0 0;2.3999999999999999 1 0;1.3999999999999999 1 0'
    new_boundary = gmp_side_3
  []
  [gmp_side_4]
    input = gmp_side_3
    type = ParsedGenerateSideset
    combinatorial_geometry = 1
    included_subdomains = Flat
    included_boundaries = Roof
    new_sideset_name = gmp_side_4
  []
[]
