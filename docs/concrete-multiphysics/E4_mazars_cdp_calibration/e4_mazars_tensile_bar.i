# E4 | Mazars tensile bar. SI units, t is imposed travel in m.
# Based on BlackBear test/tests/mazars_tensile_bar/tensile_bar.i.
[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Mesh]
  type = GeneratedMesh
  dim = 3
  elem_type = HEX8
  nx = 20
  ny = 3
  nz = 3
  xmax = 0.10
  ymax = 0.015
  zmax = 0.015
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  incremental = true
  add_variables = true
  generate_output = 'stress_xx strain_xx'
  save_in = 'react_x react_y react_z'
[]

[AuxVariables]
  [damage_index]
    order = CONSTANT
    family = MONOMIAL
  []
  [tensile_strength]
    order = CONSTANT
    family = MONOMIAL
  []
  [react_x]
  []
  [react_y]
  []
  [react_z]
  []
[]

[AuxKernels]
  [damage_index]
    type = MaterialRealAux
    variable = damage_index
    property = damage_index
    execute_on = timestep_end
  []
  # The two center elements along x lie wholly within the weak band.
  [strength]
    type = FunctionAux
    variable = tensile_strength
    function = 'if(abs(x-0.05)<=0.005,2.94e6,3.0e6)'
    execute_on = initial
  []
[]

[BCs]
  [x0]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0
  []
  [y0]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0
  []
  [z0]
    type = DirichletBC
    variable = disp_z
    boundary = back
    value = 0
  []
  [drive]
    type = FunctionDirichletBC
    variable = disp_x
    boundary = right
    function = 't'
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 30e9
    poissons_ratio = 0.2
  []
  [damage]
    type = MazarsDamage
    tensile_strength = tensile_strength
    use_old_damage = true  # lag softening as in the tensile bar benchmark
    a_t = 0.87
    a_c = 0.65
    b_t = 20000
    b_c = 2150
  []
  [stress]
    type = ComputeDamageStress
    damage_model = damage
  []
[]

[Postprocessors]
  [stress_xx]
    type = ElementAverageValue
    variable = stress_xx
  []
  [strain_xx]
    type = ElementAverageValue
    variable = strain_xx
  []
  [damage_index]
    type = ElementAverageValue
    variable = damage_index
  []
  [react_x]
    type = NodalSum
    variable = react_x
    boundary = right
  []
  [disp_x]
    type = AverageNodalVariableValue
    variable = disp_x
    boundary = right
  []
  [band_damage]
    type = PointValue
    variable = damage_index
    point = '0.0475 0.0075 0.0075'
  []
  [outer_damage]
    type = PointValue
    variable = damage_index
    point = '0.0225 0.0075 0.0075'
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = PJFNK
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_max_its = 30
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-8
  l_tol = 1e-8
  dt = 1e-7
  end_time = 2e-5
[]

[Outputs]
  exodus = true
  csv = true
[]
