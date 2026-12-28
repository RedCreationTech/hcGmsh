# Cantilever of unit thickness. I = 0.2^3/12 m^4.
# Tip displacement = -w/(8 I) [(2^4 - 1^4)/E1 + 1^4/E2].
[GlobalParams]
  displacements = 'disp_x disp_y'
  out_of_plane_strain = strain_zz
[]

[Mesh]
  [beam]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 40
    ny = 8
    xmax = 2.0
    ymax = 0.2
    elem_type = QUAD8
    subdomain_ids = 1
  []
  [stiffer_half]
    type = SubdomainBoundingBoxGenerator
    input = beam
    bottom_left = '1 0 0'
    top_right = '2 0.2 0'
    block_id = 2
  []
[]

[Variables]
  [strain_zz]
    order = SECOND
  []
[]

[Physics/SolidMechanics/QuasiStatic]
  [beam]
    strain = SMALL
    add_variables = true
    volumetric_locking_correction = true
    planar_formulation = WEAK_PLANE_STRESS
    generate_output = 'stress_xx stress_yy stress_xy vonmises_stress'
  []
[]

[Materials]
  [concrete]
    type = ComputeIsotropicElasticityTensor
    block = 1
    youngs_modulus = 30e9
    poissons_ratio = 0.2
  []
  [high_strength_concrete]
    type = ComputeIsotropicElasticityTensor
    block = 2
    youngs_modulus = 45e9
    poissons_ratio = 0.2
  []
  [stress]
    type = ComputeLinearElasticStress
  []
[]

[BCs]
  [clamp_x]
    type = DirichletBC
    boundary = left
    variable = disp_x
    value = 0
  []
  [clamp_y]
    type = DirichletBC
    boundary = left
    variable = disp_y
    value = 0
  []
  [traction]
    type = NeumannBC
    boundary = top
    variable = disp_y
    value = -50000
  []
[]

[Postprocessors]
  [tip_disp_y]
    type = PointValue
    point = '2 0.1 0'
    variable = disp_y
  []
  [mid_disp_y]
    type = PointValue
    point = '1 0.1 0'
    variable = disp_y
  []
  [max_sxx]
    type = ElementExtremeValue
    variable = stress_xx
    value_type = max
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    start_point = '0 0.1 0'
    end_point = '2 0.1 0'
    num_points = 41
    variable = disp_y
    sort_by = x
    execute_on = timestep_end
    outputs = csv
  []
[]

[Preconditioning]
  [smp]
    type = SMP
    full = true
  []
[]

[Executioner]
  type = Steady
  solve_type = PJFNK
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
[]

[Outputs]
  exodus = true
  csv = true
[]
