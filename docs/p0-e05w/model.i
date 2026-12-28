[BCs]
  [left_x_f]
    type = DirichletBC
    boundary = gmp_side_2
    value = 0
    variable = disp_x_f
  []
  [sym_y_f]
    type = DirichletBC
    boundary = gmp_side_2
    value = 0
    variable = disp_y_f
  []
  [sym_z_f]
    type = DirichletBC
    boundary = gmp_side_2
    value = 0
    variable = disp_z_f
  []
  [Pressure]
    [Press]
      boundary = gmp_side_1
      function = Ramp
      factor = 78.948115139661
      use_displaced_mesh = false
      displacements = 'disp_x disp_y disp_z'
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
  [gmp_lm_x]
    block = gmp_secondary
    order = SECOND
  []
  [gmp_lm_y]
    block = gmp_secondary
    order = SECOND
  []
  [gmp_lm_z]
    block = gmp_secondary
    order = SECOND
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
  petsc_options_iname = '-pc_type -pc_factor_mat_solver_type'
  petsc_options_value = 'lu mumps'
  dt = 1
[]

[Preconditioning/smp]
  type = SMP
  full = true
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
  [support_x_f]
    type = NodalSum
    boundary = gmp_side_2
    variable = resid_x_f
  []
  [support_y_f]
    type = NodalSum
    boundary = gmp_side_2
    variable = resid_y_f
  []
  [support_z_f]
    type = NodalSum
    boundary = gmp_side_2
    variable = resid_z_f
  []
  [Fixed_reaction_x]
    type = SumPostprocessor
    values = 'support_x_f'
  []
  [Fixed_reaction_y]
    type = SumPostprocessor
    values = 'support_y_f'
  []
  [Fixed_reaction_z]
    type = SumPostprocessor
    values = 'support_z_f'
  []
[]

[Constraints/gmp_tie_x]
  type = EqualValueConstraint
  primary_boundary = Lower
  secondary_boundary = gmp_covered
  primary_subdomain = gmp_main
  secondary_subdomain = gmp_secondary
  variable = gmp_lm_x
  secondary_variable = disp_x
  primary_variable = disp_x_f
  use_displaced_mesh = false
[]
[Constraints/gmp_tie_y]
  type = EqualValueConstraint
  primary_boundary = Lower
  secondary_boundary = gmp_covered
  primary_subdomain = gmp_main
  secondary_subdomain = gmp_secondary
  variable = gmp_lm_y
  secondary_variable = disp_y
  primary_variable = disp_y_f
  use_displaced_mesh = false
[]
[Constraints/gmp_tie_z]
  type = EqualValueConstraint
  primary_boundary = Lower
  secondary_boundary = gmp_covered
  primary_subdomain = gmp_main
  secondary_subdomain = gmp_secondary
  variable = gmp_lm_z
  secondary_variable = disp_z
  primary_variable = disp_z_f
  use_displaced_mesh = false
[]

[Mesh]
  [file]
    type = FileMeshGenerator
    file = bar.msh
  []
  [gmp_covered]
    type = ParsedGenerateSideset
    input = file
    included_boundaries = Upper
    new_sideset_name = gmp_covered
    combinatorial_geometry = 'if(x<(0.5),1,0)'
    enable_jit = false
  []
  [gmp_geometry]
    type = ElementOrderConversionGenerator
    input = gmp_covered
    conversion_type = SECOND_ORDER_NONFULL
  []
  [gmp_side_1]
    input = gmp_geometry
    type = ParsedGenerateSideset
    combinatorial_geometry = 1
    included_subdomains = Curved
    included_boundaries = Roof
    new_sideset_name = gmp_side_1
  []
  [gmp_side_2]
    input = gmp_side_1
    type = ExtraNodesetGenerator
    coord = '0 0 -1;0.5 0 -1;0.5 1 -1;0 1 -1'
    new_boundary = gmp_side_2
  []
  [gmp_trace]
    type = NodeSetsFromSideSetsGenerator
    input = gmp_side_2
  []
  [gmp_tied]
    type = ParsedGenerateNodeset
    input = gmp_trace
    new_nodeset_name = gmp_tied
    included_nodesets = gmp_covered
    expression = 1
    enable_jit = false
  []
  [gmp_untied]
    type = ParsedGenerateNodeset
    input = gmp_tied
    new_nodeset_name = gmp_untied
    included_nodesets = Upper
    excluded_nodesets = gmp_covered
    expression = 1
    enable_jit = false
  []
  [gmp_main]
    type = LowerDBlockFromSidesetGenerator
    input = gmp_untied
    new_block_name = gmp_main
    sidesets = Lower
  []
  [gmp_secondary]
    type = LowerDBlockFromSidesetGenerator
    input = gmp_main
    new_block_name = gmp_secondary
    sidesets = gmp_covered
  []
[]
