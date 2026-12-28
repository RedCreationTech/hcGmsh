# E4 | BlackBear test/tests/damage_plasticity_model/uniaxial_test.i
# MPa and unit edge length. The driven face is at x = 0.5.
[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Mesh]
  type = GeneratedMesh
  dim = 3
  elem_type = HEX8
  xmin = -0.5
  xmax = 0.5
  ymin = -0.5
  ymax = 0.5
  zmin = -0.5
  zmax = 0.5
  nx = 1
  ny = 1
  nz = 1
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  incremental = true
  add_variables = true
  generate_output = 'stress_xx strain_xx plastic_strain_xx volumetric_strain'
[]

[AuxVariables]
  [damage_index]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[AuxKernels]
  [damage_index]
    type = MaterialRealAux
    variable = damage_index
    property = damage_variable
    execute_on = timestep_end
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
    function = '-2e-5*x*t'
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 3.17e4
    poissons_ratio = 0.18
  []
  [damage_plasticity_model]
    type = DamagePlasticityStressUpdate
    biaxial_uniaxial_compressive_stress_factor = 0.109
    dilatancy_factor = 0.45
    stiff_recovery_factor = 0.001

    yield_strength_in_tension = 3.48
    ft_ep_slope_factor_at_zero_ep = 0.70
    tensile_damage_at_half_tensile_strength = 0.51
    fracture_energy_in_tension = 12.3e-3

    yield_strength_in_compression = 18.30
    maximum_strength_in_compression = 27.60
    compressive_damage_at_max_compressive_strength = 0.25
    fracture_energy_in_compression = 6.889e-2

    yield_function_tol = 1e-5
    smoothing_tol = 1e-3
  []
  [stress]
    type = ComputeMultipleInelasticDamageStress
    inelastic_models = damage_plasticity_model
    perform_finite_strain_rotations = false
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
  [plastic_strain_xx]
    type = ElementAverageValue
    variable = plastic_strain_xx
  []
  [volumetric_strain]
    type = ElementAverageValue
    variable = volumetric_strain
  []
[]

[Executioner]
  type = Transient
  solve_type = PJFNK
  line_search = none
  petsc_options = '-snes_ksp_ew'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  dt = 10
  end_time = 500
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-14
  nl_max_its = 100
[]

[Outputs]
  exodus = true
  csv = true
[]
