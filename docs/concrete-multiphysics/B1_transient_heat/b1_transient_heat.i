# Unit-length slab with insulated horizontal faces. SI units, T in K.
[Mesh]
  type = GeneratedMesh
  dim = 2
  nx = 40
  ny = 4
  xmax = 1.0
  ymax = 0.2
  elem_type = QUAD4
[]

[Variables]
  [T]
    initial_condition = 293.15
  []
[]

[Kernels]
  [storage]
    type = ADHeatConductionTimeDerivative
    variable = T
  []
  [conduction]
    type = ADHeatConduction
    variable = T
  []
  [source]
    type = ADMatHeatSource
    variable = T
    material_property = q
  []
[]

[Materials]
  [concrete]
    type = ADGenericConstantMaterial
    prop_names = 'thermal_conductivity density specific_heat q'
    prop_values = '2.0 2400 900 2000'
  []
[]

[BCs]
  [cold]
    type = DirichletBC
    variable = T
    boundary = left
    value = 293.15
  []
  [hot]
    type = DirichletBC
    variable = T
    boundary = right
    value = 373.15
  []
[]

[Postprocessors]
  [T_mid]
    type = PointValue
    point = '0.5 0.1 0'
    variable = T
  []
  [T_max]
    type = ElementExtremeValue
    variable = T
    value_type = max
  []
  [T_avg]
    type = ElementAverageValue
    variable = T
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    start_point = '0 0.1 0'
    end_point = '1 0.1 0'
    num_points = 41
    variable = T
    sort_by = x
    execute_on = timestep_end
    outputs = csv
  []
[]

[Executioner]
  type = Transient
  scheme = implicit-euler
  start_time = 0
  end_time = 360000
  dt = 18000
  solve_type = NEWTON
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
[]

[Outputs]
  exodus = true
  csv = true
[]
