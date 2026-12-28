# E8 Concrete ASR Swelling Plain Unreinforced Baseline
[Mesh]
  file = RCBeam_test_mesh.e
[]

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Physics]
  [SolidMechanics/QuasiStatic/Concrete_block]
    block = 1
    strain = small
    incremental = true
    eigenstrain_names = 'asr_expansion'
    generate_output = 'stress_xx strain_xx vonmises_stress'
  []
  [SolidMechanics/LineElement/QuasiStatic/Reinforcement_block]
    block = '2'
    truss = true
    area = area
    displacements = 'disp_x disp_y'
  []
[]

[Variables]
  [disp_x]
  []
  [disp_y]
  []
[]

[AuxVariables]
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 38.0
  []
  [area]
    order = CONSTANT
    family = MONOMIAL
  []
  [axial_stress]
    order = CONSTANT
    family = MONOMIAL
  []
  [ASR_ex]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
  [ASR_vstrain]
    order = CONSTANT
    family = MONOMIAL
    block = 1
  []
[]

[AuxKernels]
  [area]
    type = ConstantAux
    block = '2'
    variable = area
    value = 1e-6
    execute_on = 'initial timestep_begin'
  []
  [axial_stress]
    type = MaterialRealAux
    block = '2'
    variable = axial_stress
    property = axial_stress
  []
  [ASR_ex]
    type = MaterialRealAux
    block = 1
    variable = ASR_ex
    property = ASR_extent
    execute_on = timestep_end
  []
  [ASR_vstrain]
    type = MaterialRealAux
    block = 1
    variable = ASR_vstrain
    property = ASR_volumetric_strain
    execute_on = timestep_end
  []
[]

[Constraints]
  [rebar_x]
    type = ADRebarBondSlipConstraint
    secondary = 2
    primary = 1
    penalty = 1e11
    variable = 'disp_x'
    primary_variable = 'disp_x'
    max_bond_stress = 5e6
    transitional_slip_value = 1e-4
    rebar_radius = 1.0e-2
    formulation = PENALTY
    bondslip_model = concrete_rebar_model
  []
  [rebar_y]
    type = ADRebarBondSlipConstraint
    secondary = 2
    primary = 1
    penalty = 1e11
    variable = 'disp_y'
    primary_variable = 'disp_y'
    max_bond_stress = 5e6
    transitional_slip_value = 1e-4
    rebar_radius = 1.0e-2
    formulation = PENALTY
    bondslip_model = concrete_rebar_model
  []
[]

[BCs]
  [left_x]
    type = DirichletBC
    variable = disp_x
    boundary = '100'
    value = 0
  []
  [left_y]
    type = DirichletBC
    variable = disp_y
    boundary = '100'
    value = 0
  []
[]

[Materials]
  [Cijkl_concrete]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 30e9
    poissons_ratio = 0.2
    block = '1'
  []
  [asr_expansion]
    type = ConcreteASREigenstrain
    block = '1'
    eigenstrain_name = asr_expansion
    expansion_type = Isotropic
    temperature = T
    temperature_unit = Celsius
    reference_temperature = 35.0
    relative_humidity = 0.98
    rh_exponent = 4.0
    max_volumetric_expansion = 0.0036
    characteristic_time = 40.0
    latency_time = 60.0
    characteristic_activation_energy = 5400.0
    latency_activation_energy = 9400.0
    stress_latency_factor = 0.0
    compressive_strength = 40e6
    expansion_stress_limit = 8.0e6
    tensile_strength = 3.2e6
    ASR_dependent_tensile_strength = true
    residual_tensile_strength_fraction = 0.5
  []
  [stress]
    type = ComputeFiniteStrainElasticStress
    block = '1'
  []
  [truss]
    type = LinearElasticTruss
    block = '2'
    youngs_modulus = 1e6
  []
[]

[Postprocessors]
  [conc_strain_xx]
    type = ElementAverageValue
    variable = strain_xx
    block = '1'
  []
  [conc_stress_xx]
    type = ElementAverageValue
    variable = stress_xx
    block = '1'
  []
  [rebar_axial_stress]
    type = ElementAverageValue
    variable = axial_stress
    block = '2'
  []
  [asr_extent]
    type = ElementAverageValue
    variable = ASR_ex
    block = '1'
  []
[]

[Preconditioning/SMP]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_max_its = 20
  nl_rel_tol = 1e-8
  nl_abs_tol = 1e-8
  dt = 1296000.0
  end_time = 31536000.0
[]

[Outputs]
  exodus = true
  csv = true
[]
