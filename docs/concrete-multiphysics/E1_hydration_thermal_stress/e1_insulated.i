# E1 | insulated half-section, SI units. Right face h = 2.5 W/(m^2 K).
# Both y faces are restrained. stress_yy is positive in tension.
[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  type = GeneratedMesh
  dim = 2
  elem_type = QUAD4
  nx = 25
  ny = 10
  xmax = 1.0
  ymax = 0.5
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  add_variables = true
  eigenstrain_names = thermal_expansion
  generate_output = 'stress_xx stress_yy vonmises_stress'
[]

[Variables]
  [T]
    initial_condition = 293.15
  []
  [hydration]
    initial_condition = 0
    scaling = 1.05e8
  []
[]

[Functions]
  # u exp(-u) peaks at u = 1. The rate also depends on local temperature
  # and the remaining cement fraction. tau = 43200 s.
  [envelope]
    type = ParsedFunction
    expression = '(t/43200)*exp(-t/43200)/43200'
  []
[]

[Kernels]
  [storage]
    type = ADHeatConductionTimeDerivative
    variable = T
    use_displaced_mesh = false
  []
  [diffusion]
    type = ADHeatConduction
    variable = T
    use_displaced_mesh = false
  []
  [heat_release]
    type = ADMatHeatSource
    variable = T
    material_property = hydration_rate
    scalar = 1.05e8  # J/m^3 at complete hydration
    use_displaced_mesh = false
  []
  [degree_dt]
    type = ADTimeDerivative
    variable = hydration
  []
  [reaction]
    type = ADMatHeatSource
    variable = hydration
    material_property = hydration_rate
  []
[]

[Materials]
  [thermal_properties]
    type = ADGenericConstantMaterial
    prop_names = 'density specific_heat thermal_conductivity'
    prop_values = '2400 950 2.2'
  []
  [decay]
    type = ADGenericFunctionMaterial
    prop_names = decay_fn
    prop_values = envelope
  []
  [arrhenius]
    type = ADArrheniusMaterialProperty
    temperature = T
    initial_temperature = 293.15
    property_name = arrh_factor
    frequency_factor = 1.0
    activation_energy = 33257.84
    gas_constant = 8.31446
  []
  [kinetics]
    type = ADParsedMaterial
    property_name = hydration_rate
    coupled_variables = hydration
    material_property_names = 'arrh_factor decay_fn'
    expression = 'exp(4000/293.15)*arrh_factor*decay_fn*(1-hydration)'
  []
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 28e9
    poissons_ratio = 0.2
  []
  [thermal_strain]
    type = ComputeThermalExpansionEigenstrain
    eigenstrain_name = thermal_expansion
    temperature = T
    thermal_expansion_coeff = 1e-5
    stress_free_temperature = 293.15
  []
  [stress]
    type = ComputeLinearElasticStress
  []
[]

[BCs]
  [surface]
    type = ConvectiveFluxFunction
    boundary = right
    variable = T
    T_infinity = 293.15
    coefficient = 2.5
  []
  [core]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0
  []
  [vertical_restraint]
    type = DirichletBC
    variable = disp_y
    boundary = 'bottom top'
    value = 0
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'T stress_yy'
    start_point = '0 0.25 0'
    end_point = '1 0.25 0'
    num_points = 26
    sort_by = x
    warn_discontinuous_face_values = false
    execute_on = timestep_end
  []
[]

[Postprocessors]
  [T_surf]
    type = PointValue
    variable = T
    point = '1 0.25 0'
  []
  [delta_T]
    type = ParsedPostprocessor
    pp_names = 'T_core T_surf'
    expression = 'T_core - T_surf'
  []
  # Signed maximum, including when the entire section is compressive.
  [max_tensile_syy]
    type = ElementExtremeValue
    variable = stress_yy
    value_type = max
  []
  [surf_syy]
    type = PointValue
    variable = stress_yy
    point = '1 0.25 0'
  []
  [T_core]
    type = PointValue
    variable = T
    point = '0 0.25 0'
  []
  [degree_core]
    type = PointValue
    variable = hydration
    point = '0 0.25 0'
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  scheme = implicit-euler
  solve_type = NEWTON
  line_search = none
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  dt = 14400
  end_time = 604800
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-7
[]

[Outputs]
  exodus = true
  csv = true
[]
