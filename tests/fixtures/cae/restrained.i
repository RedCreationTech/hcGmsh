# Teaching prism. The active list selects free or axially restrained expansion.
# SI units. The prescribed uniform temperature represents the final state.
[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]
[Mesh]
  [bar]
    type = FileMeshGenerator
    file = 'bar.msh'
  []
[]
[AuxVariables]
  [T]
    initial_condition = 313.15
  []
[]
[Physics/SolidMechanics/QuasiStatic]
  [solid]
    strain = SMALL
    add_variables = true
    automatic_eigenstrain_names = true
    generate_output = 'stress_xx stress_yy stress_zz'
  []
[]
[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 3e10
    poissons_ratio = 0.2
  []
  [thermal]
    type = ComputeThermalExpansionEigenstrain
    temperature = T
    stress_free_temperature = 293.15
    thermal_expansion_coeff = 1e-5
    eigenstrain_name = thermal_expansion
  []
  [stress]
    type = ComputeLinearElasticStress
  []
[]
[BCs]
  active = 'left_x sym_y sym_z right_x'
  [left_x]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0
  []
  [sym_y]
    type = DirichletBC
    variable = disp_y
    boundary = ysym
    value = 0
  []
  [sym_z]
    type = DirichletBC
    variable = disp_z
    boundary = zsym
    value = 0
  []
  [right_x]
    type = DirichletBC
    variable = disp_x
    boundary = right
    value = 0
  []
[]
[Postprocessors]
  [T_mean]
    type = ElementAverageValue
    variable = T
    execute_on = TIMESTEP_END
  []
  [ux_right]
    type = SideAverageValue
    variable = disp_x
    boundary = right
    execute_on = TIMESTEP_END
  []
  [sxx_mean]
    type = ElementAverageValue
    variable = stress_xx
    execute_on = TIMESTEP_END
  []
[]
[Executioner]
  type = Steady
  solve_type = PJFNK
  nl_abs_tol = 1e-6
  nl_rel_tol = 1e-10
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
[]
[Outputs]
  exodus = true
  csv = true
[]
