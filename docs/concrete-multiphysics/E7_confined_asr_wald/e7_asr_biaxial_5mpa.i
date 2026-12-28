# E7 | biaxial 5mpa. Time in seconds, stresses in Pa, T in deg C.
# Compare ASR eigenstrains separately from load-induced elastic strain.
# The ASR model uses the previous stress. The first increment is unconfined.
[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Mesh]
  type = GeneratedMesh
  dim = 3
  elem_type = HEX8
  nx = 1
  ny = 1
  nz = 1
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  incremental = true
  add_variables = true
  eigenstrain_names = asr_expansion
  generate_output = 'stress_xx stress_yy stress_zz strain_xx strain_yy strain_zz'
[]

[AuxVariables]
  [T]
    initial_condition = 38
  []
  [ASR_extent]
    order = CONSTANT
    family = MONOMIAL
  []
  [ASR_volumetric_strain]
    order = CONSTANT
    family = MONOMIAL
  []
  [damage_index]
    order = CONSTANT
    family = MONOMIAL
  []
  [ASR_xx]
    order = CONSTANT
    family = MONOMIAL
  []
  [ASR_yy]
    order = CONSTANT
    family = MONOMIAL
  []
  [ASR_zz]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[AuxKernels]
  [ASR_extent]
    type = MaterialRealAux
    variable = ASR_extent
    property = ASR_extent
    execute_on = timestep_end
  []
  [ASR_volumetric_strain]
    type = MaterialRealAux
    variable = ASR_volumetric_strain
    property = ASR_volumetric_strain
    execute_on = timestep_end
  []
  [damage_index]
    type = MaterialRealAux
    variable = damage_index
    property = damage_index
    execute_on = timestep_end
  []
  [ASR_xx]
    type = RankTwoAux
    variable = ASR_xx
    rank_two_tensor = asr_expansion
    index_i = 0
    index_j = 0
    execute_on = timestep_end
  []
  [ASR_yy]
    type = RankTwoAux
    variable = ASR_yy
    rank_two_tensor = asr_expansion
    index_i = 1
    index_j = 1
    execute_on = timestep_end
  []
  [ASR_zz]
    type = RankTwoAux
    variable = ASR_zz
    rank_two_tensor = asr_expansion
    index_i = 2
    index_j = 2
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
  [pressure_x]
    type = NeumannBC
    variable = disp_x
    boundary = right
    value = -5e6
  []
  [pressure_y]
    type = NeumannBC
    variable = disp_y
    boundary = top
    value = -5e6
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 37.3e9
    poissons_ratio = 0.22
  []
  [ASR_expansion]
    type = ConcreteASREigenstrain
    expansion_type = Anisotropic

    reference_temperature = 35.0
    temperature_unit = Celsius
    max_volumetric_expansion = 0.00262

    characteristic_time = 68.9
    latency_time = 111.0
    characteristic_activation_energy = 5400.0
    latency_activation_energy = 9400.0

    compressive_strength = 60e6  # common to all cubes, including the 50 MPa case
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

  [microcracking]
    type = ConcreteExpansionMicrocrackingDamage
    microcracking_eigenstrain_name = asr_expansion
    microcracking_initiation_strain = 1e-4
    microcracking_strain_branch = 3e-3
    assume_isotropic_expansion = false
    include_confinement_effects = true
    expansion_stress_limit = 8e6
  []
  [stress]
    type = ComputeDamageStress
    damage_model = microcracking
  []
[]

[Postprocessors]
  [ASR_extent]
    type = ElementAverageValue
    variable = ASR_extent
  []
  [ASR_volumetric_strain]
    type = ElementAverageValue
    variable = ASR_volumetric_strain
  []
  [damage_index]
    type = ElementAverageValue
    variable = damage_index
  []
  [ASR_xx]
    type = ElementAverageValue
    variable = ASR_xx
  []
  [ASR_yy]
    type = ElementAverageValue
    variable = ASR_yy
  []
  [ASR_zz]
    type = ElementAverageValue
    variable = ASR_zz
  []
  [stress_xx]
    type = ElementAverageValue
    variable = stress_xx
  []
  [stress_yy]
    type = ElementAverageValue
    variable = stress_yy
  []
  [stress_zz]
    type = ElementAverageValue
    variable = stress_zz
  []
  [strain_xx]
    type = ElementAverageValue
    variable = strain_xx
  []
  [strain_yy]
    type = ElementAverageValue
    variable = strain_yy
  []
  [strain_zz]
    type = ElementAverageValue
    variable = strain_zz
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = NEWTON
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  dt = 216000  # 2.5 days
  end_time = 31536000
  nl_abs_tol = 1e-6
  nl_rel_tol = 1e-10
[]

[Outputs]
  exodus = true
  csv = true
[]
