# E5: Mode-II Pure Shear Bilinear CZM Calibration (fs=6.0 MPa, GIIc=400 N/m)
[Mesh]
  [msh]
    type = GeneratedMeshGenerator
    dim = 2
    xmax = 0.05
    ymax = 0.10
    nx = 1
    ny = 2
  []
  [block1]
    type = SubdomainBoundingBoxGenerator
    input = msh
    bottom_left = '0 0 0'
    top_right = '0.05 0.05 0'
    block_id = 1
    block_name = 'Block1'
  []
  [block2]
    type = SubdomainBoundingBoxGenerator
    input = block1
    bottom_left = '0 0.05 0'
    top_right = '0.05 0.10 0'
    block_id = 2
    block_name = 'Block2'
  []
  [split]
    type = BreakMeshByBlockGenerator
    input = block2
  []
[]

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[AuxVariables]
  [react_x]
  []
  [react_y]
  []
[]

[Physics/SolidMechanics/QuasiStatic]
  [all]
    strain = FINITE
    add_variables = true
    use_automatic_differentiation = true
    decomposition_method = TaylorExpansion
    generate_output = 'stress_xx stress_yy stress_xy vonmises_stress'
    save_in = 'react_x react_y'
  []
[]

[Physics/SolidMechanics/CohesiveZone]
  [czm_ik]
    boundary = 'Block1_Block2'
  []
[]

[BCs]
  [bot_x]
    type = DirichletBC
    preset = true
    boundary = bottom
    variable = disp_x
    value = 0
  []
  [bot_y]
    type = DirichletBC
    preset = true
    boundary = bottom
    variable = disp_y
    value = 0
  []
  [top_x]
    type = FunctionDirichletBC
    preset = true
    boundary = top
    variable = disp_x
    function = '2.4e-4 * t'
  []
  [top_y]
    type = DirichletBC
    preset = true
    boundary = top
    variable = disp_y
    value = 0
  []
[]

[Materials]
  [elasticity_tensor]
    type = ADComputeIsotropicElasticityTensor
    youngs_modulus = 30e9
    poissons_ratio = 0.2
  []
  [stress]
    type = ADComputeFiniteStrainElasticStress
  []
  [czm]
    type = BiLinearMixedModeTraction
    boundary = 'Block1_Block2'
    penalty_stiffness = 1e13
    GI_c = 100.0
    GII_c = 400.0
    normal_strength = 3.2e6
    shear_strength = 6.0e6
    displacements = 'disp_x disp_y'
    eta = 2.2
    viscosity = 1e-4
  []
[]

[Postprocessors]
  [top_disp]
    type = SideAverageValue
    variable = disp_x
    boundary = top
  []
  [avg_traction]
    type = ElementAverageValue
    variable = stress_xy
  []
  [react_force]
    type = NodalSum
    variable = react_x
    boundary = top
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
  automatic_scaling = true
  nl_max_its = 30
  nl_rel_tol = 1e-9
  nl_abs_tol = 1e-8
  dt = 0.02
  end_time = 1.0
[]

[Outputs]
  exodus = true
  csv = true
[]
