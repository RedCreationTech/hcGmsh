# Plane-strain slab. Temperature in degrees Celsius, time in seconds.
[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  [slab]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 30
    ny = 4
    xmax = 0.3
    ymax = 0.05
    elem_type = QUAD4
    subdomain_ids = 1
  []
[]

[Variables]
  [T]
    initial_condition = 30
  []
  [rh]
    initial_condition = 0.95
  []
[]

[Physics/SolidMechanics/QuasiStatic]
  [slab]
    strain = SMALL
    add_variables = true
    eigenstrain_names = thermal_expansion
    generate_output = 'stress_xx stress_yy vonmises_stress'
  []
[]

[Kernels]
  [heat_storage]
    type = ConcreteThermalTimeIntegration
    variable = T
  []
  [conduction]
    type = ConcreteThermalConduction
    variable = T
  []
  [convection]
    type = ConcreteThermalConvection
    variable = T
    relative_humidity = rh
  []
  [latent_heat]
    type = ConcreteLatentHeat
    variable = T
    H = rh
  []
  [moisture_storage]
    type = ConcreteMoistureTimeIntegrationMassLumped
    variable = rh
  []
  [diffusion]
    type = ConcreteMoistureDiffusion
    variable = rh
    temperature = T
  []
[]

[Materials]
  [concrete]
    type = ConcreteThermalMoisture
    temperature = T
    relative_humidity = rh
    cement_mass = 354
    aggregate_mass = 1877
    water_to_cement_ratio = 0.435
    thermal_model = KODUR-2004
    aggregate_type = Siliceous
    moisture_model = Mensi
    A = 1.042e-13
    B = 0.05
  []
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 30e9
    poissons_ratio = 0.2
  []
  [expansion]
    type = ComputeThermalExpansionEigenstrain
    temperature = T
    stress_free_temperature = 30
    thermal_expansion_coeff = 1e-5
    eigenstrain_name = thermal_expansion
  []
  [stress]
    type = ComputeLinearElasticStress
  []
[]

[BCs]
  [heating]
    type = FunctionDirichletBC
    variable = T
    boundary = left
    function = '30 + 90*t/864000'
  []
  [drying]
    type = DirichletBC
    variable = rh
    boundary = left
    value = 0.50
  []
  [cold]
    type = DirichletBC
    variable = T
    boundary = right
    value = 30
  []
  [moist]
    type = DirichletBC
    variable = rh
    boundary = right
    value = 0.95
  []
  [restrain_y]
    type = DirichletBC
    variable = disp_y
    boundary = 'bottom top'
    value = 0
  []
  [restrain_x]
    type = DirichletBC
    variable = disp_x
    boundary = right
    value = 0
  []
[]

[Postprocessors]
  [T_avg]
    type = ElementAverageValue
    variable = T
  []
  [rh_avg]
    type = ElementAverageValue
    variable = rh
  []
  [stress_yy_avg]
    type = ElementAverageValue
    variable = stress_yy
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    start_point = '0 0.025 0'
    end_point = '0.3 0.025 0'
    num_points = 31
    variable = 'T rh stress_yy'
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
  type = Transient
  dt = 86400
  end_time = 864000
  solve_type = PJFNK
  automatic_scaling = true
  nl_rel_tol = 1e-9
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
[]

[Outputs]
  exodus = true
  csv = true
[]
