# E3 Unit Calibration: ConcreteDryingShrinkage (exponent=1)
[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]
[Mesh]
  type = GeneratedMesh
  dim = 3
  nx = 1
  ny = 1
  nz = 1
  elem_type = HEX8
[]
[Functions/h_fn]
  type = PiecewiseLinear
  x = '0 10 20'
  y = '1.0 0.5 0.8'
[]
[AuxVariables/h]
  order = FIRST
  family = LAGRANGE
[]
[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  add_variables = true
  generate_output = 'stress_xx strain_xx'
  eigenstrain_names = 'shrinkage'
[]
[AuxKernels/humidity]
  type = FunctionAux
  variable = h
  function = h_fn
[]
[BCs]
  [symmx]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0
  []
  [symmy]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0
  []
  [symmz]
    type = DirichletBC
    variable = disp_z
    boundary = back
    value = 0
  []
[]
[Materials]
  [stress]
    type = ComputeLinearElasticStress
  []
  [concrete]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 30e9
    poissons_ratio = 0.2
  []
  [shrinkage]
    type = ConcreteDryingShrinkage
    eigenstrain_name = shrinkage
    humidity = h
    drying_shrinkage_coefficient = -6.0e-4
    exponent = 1
  []
[]
[Postprocessors]
  [strain_xx]
    type = ElementAverageValue
    variable = strain_xx
  []
  [stress_xx]
    type = ElementAverageValue
    variable = stress_xx
  []
  [humidity]
    type = ElementAverageValue
    variable = h
  []
[]
[Preconditioning/smp]
  type = SMP
  full = true
[]
[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  line_search = none
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_abs_tol = 1e-8
  nl_rel_tol = 1e-8
  dt = 1
  end_time = 20
[]
[Outputs]
  exodus = true
  csv = true
[]
