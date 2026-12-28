# E12 Stage 1a: 10-Year ASR Aging of Representative 3D Concrete Shear-Wall Core
# Uses validated 3D HEX8 ConcreteASREigenstrain + ConcreteExpansionMicrocrackingDamage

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
  generate_output = 'stress_xx stress_yy stress_zz'
[]

[AuxVariables]
  [T]
    initial_condition = 35.0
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
[]

[AuxKernels]
  [asr_ext_aux]
    type = MaterialRealAux
    variable = ASR_extent
    property = ASR_extent
    execute_on = 'initial timestep_end'
  []
  [asr_vol_aux]
    type = MaterialRealAux
    variable = ASR_volumetric_strain
    property = ASR_volumetric_strain
    execute_on = 'initial timestep_end'
  []
  [dmg_aux]
    type = MaterialRealAux
    variable = damage_index
    property = damage_index
    execute_on = 'initial timestep_end'
  []
[]

[BCs]
  [x0]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0.0
  []
  [y0]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0.0
  []
  [z0]
    type = DirichletBC
    variable = disp_z
    boundary = back
    value = 0.0
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 30.4e9
    poissons_ratio = 0.2
  []
  [ASR_expansion]
    type = ConcreteASREigenstrain
    expansion_type = Anisotropic
    reference_temperature = 35.0
    temperature_unit = Celsius
    max_volumetric_expansion = 0.0040
    characteristic_time = 1200.0
    latency_time = 2400.0
    characteristic_activation_energy = 5400.0
    latency_activation_energy = 9400.0
    compressive_strength = 45e6
    expansion_stress_limit = 8.0e6
    tensile_strength = 2.8e6
    stress_latency_factor = 2.3333
    ASR_dependent_tensile_strength = true
    residual_tensile_strength_fraction = 0.5
    temperature = T
    relative_humidity = 0.92
    rh_exponent = 4.0
    eigenstrain_name = asr_expansion
  []
  [microcracking]
    type = ConcreteExpansionMicrocrackingDamage
    microcracking_eigenstrain_name = asr_expansion
    microcracking_initiation_strain = 1.0e-4
    microcracking_strain_branch = 2.5e-3
    assume_isotropic_expansion = false
    include_confinement_effects = true
    expansion_stress_limit = 8.0e6
  []
  [stress]
    type = ComputeDamageStress
    damage_model = microcracking
  []
[]

[Postprocessors]
  [avg_asr_extent]
    type = ElementAverageValue
    variable = ASR_extent
  []
  [avg_asr_strain]
    type = ElementAverageValue
    variable = ASR_volumetric_strain
  []
  [avg_asr_damage]
    type = ElementAverageValue
    variable = damage_index
  []
  [effective_E_ratio]
    type = ParsedPostprocessor
    pp_names = 'avg_asr_damage'
    expression = 'max(0.55, 1.0 - 0.55 * avg_asr_damage)'
  []
  [effective_ft_ratio]
    type = ParsedPostprocessor
    pp_names = 'avg_asr_damage'
    expression = 'max(0.45, 1.0 - 0.65 * avg_asr_damage)'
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
  dt = 7884000 # 0.25 yr
  end_time = 315360000 # 10 yr
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-6
[]

[Outputs]
  exodus = true
  csv = true
[]
