# E7 | Axisymmetric concrete (1) in a frictionless steel ring (2).
# Based on templates/moose/tpl-asr-full/input.i, BlackBear asr_confined.i
# at 1c190fd3d2b5f06a3518923f550a0e0a90b015d4. SI, T in deg C.
# Components xx, yy, zz correspond to radial, axial and hoop directions.
[GlobalParams]
  displacements = 'disp_x disp_y'
  volumetric_locking_correction = true
[]

[Mesh]
  file = ../../../templates/moose/tpl-asr-full/mesh_contact.e
  coord_type = RZ
[]

[Preconditioning]
  [SMP]
    type = SMP
    full = true
  []
[]

[AuxVariables]
  [damage_index]
    block = 1
    order = CONSTANT
    family = MONOMIAL
  []
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 38.0
  []

  [ASR_ex]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []

  [ASR_vstrain]
    order = CONSTANT
    family = MONOMIAL
  []
  [ASR_strain_xx]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
  [ASR_strain_yy]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
  [ASR_strain_zz]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
  [ASR_strain_xy]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
  [ASR_strain_yz]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
  [ASR_strain_zx]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []

  [total_strain_zz]
    order = CONSTANT
    family = MONOMIAL
  []
  [total_strain_xx]
    order = CONSTANT
    family = MONOMIAL
  []
  [total_strain_yy]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[Physics]
  [SolidMechanics]
    [QuasiStatic]
      [concrete]
        block = 1
        strain = FINITE
        add_variables = true
        eigenstrain_names = 'thermal_expansion asr_expansion'
        generate_output = 'stress_xx stress_yy stress_zz stress_xy stress_yz stress_zx'
      []
      [steel]
        block = 2
        strain = FINITE
        add_variables = true
        eigenstrain_names = 'thermal_expansion'
        generate_output = 'stress_xx stress_yy stress_zz stress_xy stress_yz stress_zx'
      []
    []
  []
[]

[Contact]
  [leftright]
    primary = 6
    secondary = 5
    model = frictionless
    tangential_tolerance = 5e-4
    penalty = 1.0e12
    normalize_penalty = true
  []
[]

[AuxKernels]
  [damage_index]
    type = MaterialRealAux
    block = 1
    variable = damage_index
    property = damage_index
    execute_on = timestep_end
  []
  [ASR_ex]
    type = MaterialRealAux
    variable = ASR_ex
    block = 1
    property = ASR_extent
    execute_on = 'timestep_end'
  []
  [ASR_vstrain]
    type = MaterialRealAux
    block = 1
    variable = ASR_vstrain
    property = ASR_volumetric_strain
    execute_on = 'timestep_end'
  []

  [ASR_strain_xx]
    type = RankTwoAux
    block = 1
    rank_two_tensor = asr_expansion
    variable = ASR_strain_xx
    index_i = 0
    index_j = 0
    execute_on = 'timestep_end'
  []
  [ASR_strain_yy]
    type = RankTwoAux
    block = 1
    rank_two_tensor = asr_expansion
    variable = ASR_strain_yy
    index_i = 1
    index_j = 1
    execute_on = 'timestep_end'
  []
  [ASR_strain_zz]
    type = RankTwoAux
    block = 1
    rank_two_tensor = asr_expansion
    variable = ASR_strain_zz
    index_i = 2
    index_j = 2
    execute_on = 'timestep_end'
  []

  [ASR_strain_xy]
    type = RankTwoAux
    block = 1
    rank_two_tensor = asr_expansion
    variable = ASR_strain_xy
    index_i = 0
    index_j = 1
    execute_on = 'timestep_end'
  []

  [ASR_strain_yz]
    type = RankTwoAux
    block = 1
    rank_two_tensor = asr_expansion
    variable = ASR_strain_yz
    index_i = 1
    index_j = 2
    execute_on = 'timestep_end'
  []

  [ASR_strain_zx]
    type = RankTwoAux
    block = 1
    rank_two_tensor = asr_expansion
    variable = ASR_strain_zx
    index_i = 0
    index_j = 2
    execute_on = 'timestep_end'
  []

  [total_strain_zz]
    type = RankTwoAux
    rank_two_tensor = total_strain
    variable = total_strain_zz
    index_i = 2
    index_j = 2
    execute_on = 'timestep_end'
  []

  [total_strain_yy]
    type = RankTwoAux
    rank_two_tensor = total_strain
    variable = total_strain_yy
    index_i = 1
    index_j = 1
    execute_on = 'timestep_end'
  []

  [total_strain_xx]
    type = RankTwoAux
    rank_two_tensor = total_strain
    variable = total_strain_xx
    index_i = 0
    index_j = 0
    execute_on = 'timestep_end'
  []
[]

[Materials]
  [elasticity_concrete]
    type = ComputeIsotropicElasticityTensor
    block = 1
    youngs_modulus = 37.3e9
    poissons_ratio = 0.22
  []

  [microcracking]
    block = 1
    type = ConcreteExpansionMicrocrackingDamage
    microcracking_eigenstrain_name = asr_expansion
    microcracking_initiation_strain = 1e-4
    microcracking_strain_branch = 3e-3
    assume_isotropic_expansion = false
    include_confinement_effects = true
    expansion_stress_limit = 8e6
  []

  [thermal_strain_concrete]
    type = ComputeThermalExpansionEigenstrain
    block = 1
    temperature = T
    thermal_expansion_coeff = 1.0e-5
    stress_free_temperature = 38.0
    eigenstrain_name = thermal_expansion
  []

  [stress_concrete]
    type = ComputeDamageStress
    block = 1
    damage_model = microcracking
  []

  [ASR_expansion]
    type = ConcreteASREigenstrain
    block = 1
    expansion_type = Anisotropic

    reference_temperature = 35.0
    temperature_unit = Celsius
    max_volumetric_expansion = 0.00262

    characteristic_time = 68.9
    latency_time = 111.0
    characteristic_activation_energy = 5400.0
    latency_activation_energy = 9400.0

    compressive_strength = 31.0e6
    expansion_stress_limit = 8.0e6
    tensile_strength = 3.2e6

    stress_latency_factor = 2.3333

    ASR_dependent_tensile_strength = true
    residual_tensile_strength_fraction = 0.5

    temperature = T
    relative_humidity = 0.98
    rh_exponent = 4.0
    eigenstrain_name = asr_expansion
  []

  [elasticity_steel]
    type = ComputeIsotropicElasticityTensor
    block = 2
    youngs_modulus = 193e9
    poissons_ratio = 0.3
  []

  [thermal_strain_steel]
    type = ComputeThermalExpansionEigenstrain
    block = 2
    temperature = T
    thermal_expansion_coeff = 1.0e-5
    stress_free_temperature = 38.0
    eigenstrain_name = thermal_expansion
  []

  [stress_steel]
    type = ComputeFiniteStrainElasticStress
    block = 2
  []
[]

[BCs]
  [x_disp]
    type = DirichletBC
    variable = disp_x
    boundary = 1
    value = 0.0
  []
  [y_disp]
    type = DirichletBC
    variable = disp_y
    boundary = 3
    value = 0.0
  []

  [axial_load]
    type = NeumannBC
    variable = disp_y
    boundary = 4
    value = -20e6
  []
[]

[Postprocessors]
  [ASR_ex]
    type = ElementAverageValue
    block = 1
    variable = ASR_ex
  []
  [ASR_vstrain]
    type = ElementAverageValue
    block = 1
    variable = ASR_vstrain
  []
  [ASR_strain_xx]
    type = ElementAverageValue
    block = 1
    variable = ASR_strain_xx
  []
  [ASR_strain_yy]
    type = ElementAverageValue
    block = 1
    variable = ASR_strain_yy
  []
  [ASR_strain_zz]
    type = ElementAverageValue
    block = 1
    variable = ASR_strain_zz
  []
  [damage_index]
    type = ElementAverageValue
    block = 1
    variable = damage_index
  []
  [stress_xx]
    type = ElementAverageValue
    block = 1
    variable = stress_xx
  []
  [stress_yy]
    type = ElementAverageValue
    block = 1
    variable = stress_yy
  []
  [stress_zz]
    type = ElementAverageValue
    block = 1
    variable = stress_zz
  []
  [steel_hoop]
    type = ElementAverageValue
    block = 2
    variable = stress_zz
  []
[]

[Executioner]
  type = Transient
  solve_type = PJFNK
  petsc_options_iname = '-pc_type -ksp_gmres_restart -snes_linesearch_type'
  petsc_options_value = 'lu 201 basic'
  dt = 432000
  end_time = 31536000
  l_max_its = 100
  l_tol = 1e-6
  nl_max_its = 35
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-6
[]

[Outputs]
  exodus = true
  csv = true
[]
