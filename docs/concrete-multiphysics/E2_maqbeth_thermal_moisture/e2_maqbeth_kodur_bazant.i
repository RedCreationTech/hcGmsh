# E2 MAQBETH 1D axisymmetric concrete thermal-moisture benchmark: KODUR-2004 + Bazant (T>=28C)
[Problem]
  type = ReferenceResidualProblem
  reference_vector = 'ref'
  extra_tag_vectors = 'ref'
[]

[Mesh]
  file = maqbeth_1d.e
  construct_side_list_from_node_list = true
  coord_type = RZ
[]

[Functions]
  [temp_hist]
    type = PiecewiseLinear
    x = '0.0 36000.0 114120.0 138600.0 213120.0'
    y = '28.0 28.0 150.0 80.0 200.0'
  []
[]

[Variables]
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 28.0
  []
  [rh]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.96
  []
[]

[AuxVariables]
  [thermal_conductivity]
    order = CONSTANT
    family = MONOMIAL
  []
  [humidity_diffusivity]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[Kernels]
  [T_td]
    type = ConcreteThermalTimeIntegration
    variable = T
    extra_vector_tags = 'ref'
  []
  [T_diff]
    type = ConcreteThermalConduction
    variable = T
    extra_vector_tags = 'ref'
  []
  [T_conv]
    type = ConcreteThermalConvection
    variable = T
    relative_humidity = rh
    extra_vector_tags = 'ref'
  []
  [T_adsorption]
    type = ConcreteLatentHeat
    variable = T
    H = rh
    extra_vector_tags = 'ref'
  []
  [rh_td]
    type = ConcreteMoistureTimeIntegrationMassLumped
    variable = rh
    extra_vector_tags = 'ref'
  []
  [h_diff]
    type = ConcreteMoistureDiffusion
    variable = rh
    temperature = T
    extra_vector_tags = 'ref'
  []
[]

[AuxKernels]
  [k]
    type = MaterialRealAux
    variable = thermal_conductivity
    property = thermal_conductivity
    execute_on = 'timestep_end'
  []
  [rh_diff]
    type = MaterialRealAux
    variable = humidity_diffusivity
    property = humidity_diffusivity
    execute_on = 'timestep_end'
  []
[]

[Materials]
  [concrete]
    type = ConcreteThermalMoisture
    block = 1
    cement_mass = 354.0
    aggregate_mass = 1877.0
    thermal_model = KODUR-2004
    aggregate_type = Siliceous
    water_to_cement_ratio = 0.435
    moisture_model = Bazant
    D1 = 3.0e-10
    n = 16
    critical_relative_humidity = 0.75
    coupled_moisture_diffusivity_factor = 1e-5
    relative_humidity = rh
    temperature = T
  []
[]

[BCs]
  [T_left]
    type = FunctionDirichletBC
    variable = T
    boundary = '1'
    function = temp_hist
  []
  [T_right]
    type = ConvectiveFluxBC
    variable = T
    boundary = '2'
    final = 28.0
    rate = 10.0
  []
  [rh_left]
    type = SpecifiedVaporPressureBC
    variable = rh
    boundary = '1'
    duration = 3600
    vapor_pressure = 2500.0
    temperature = T
  []
  [rh_right]
    type = SpecifiedVaporPressureBC
    variable = rh
    boundary = '2'
    duration = 3600
    vapor_pressure = 2500.0
    temperature = T
  []
[]

[Postprocessors]
  [T_inner]
    type = SideAverageValue
    variable = T
    boundary = '1'
  []
  [T_outer]
    type = SideAverageValue
    variable = T
    boundary = '2'
  []
  [T_avg]
    type = ElementAverageValue
    variable = T
  []
  [rh_avg]
    type = ElementAverageValue
    variable = rh
  []
  [k_avg]
    type = ElementAverageValue
    variable = thermal_conductivity
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    start_point = '0.5 0 0'
    end_point = '1.1 0 0'
    num_points = 61
    variable = 'T rh'
    sort_by = x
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
  solve_type = 'PJFNK'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  automatic_scaling = true
  dt = 20000
  end_time = 900000.0
  l_max_its = 50
  l_tol = 1e-6
  nl_max_its = 12
  nl_rel_tol = 1e-6
  nl_abs_tol = 1e-9
  [Predictor]
    type = SimplePredictor
    scale = 1.0
    skip_times_old = '0.0 36000.0 114120.0 138600.0 213120.0'
  []
[]

[Outputs]
  exodus = true
  csv = true
[]
