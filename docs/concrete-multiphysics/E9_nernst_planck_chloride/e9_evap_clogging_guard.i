# E9.3 Evaporative Crystallization / Pore-Clogging Limiter Guard
# Prevents unbounded zero-flux OutflowBC concentration blow-up at drying surface (x=0.04 m)
# Effective wicking velocity v_eff = v_evap * max(0, 1 - c_cl / 6100)^2 smoothly shuts off
# transport as pore space clogs near NaCl saturation c_sat = 6100 mol/m^3.

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 80
    ny = 4
    xmin = 0.0
    xmax = 0.04
    ymin = 0.0
    ymax = 0.004
  []
[]

[Variables]
  [c_cl]
    order = FIRST
    family = LAGRANGE
    initial_condition = 513.0
  []
[]

[AuxVariables]
  [x_coord]
    order = FIRST
    family = LAGRANGE
  []
  [porosity_open]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[AuxKernels]
  [x_coord_aux]
    type = FunctionAux
    variable = x_coord
    function = 'x'
    execute_on = 'INITIAL'
  []
  [porosity_open_aux]
    type = ParsedAux
    variable = porosity_open
    coupled_variables = 'c_cl'
    expression = 'max(0.0, 1.0 - c_cl / 6100.0)^2'
    execute_on = 'initial timestep_end'
  []
[]

[Kernels]
  [cl_td]
    type = ADTimeDerivative
    variable = c_cl
  []
  [cl_diff]
    type = ADMatDiffusion
    variable = c_cl
    diffusivity = D_cl
  []
  [evap_wick]
    type = ADConservativeAdvection
    variable = c_cl
    velocity_material = v_evap_vec
    upwinding_type = full
  []
[]

[Materials]
  [diff_prop]
    type = ADGenericConstantMaterial
    prop_names = 'D_cl'
    prop_values = '2.0e-11'
  []
  [v_evap_scalar_mat]
    type = ADParsedMaterial
    property_name = v_evap_eff
    coupled_variables = 'c_cl'
    # Capillary evaporation wicking velocity (2.5e-7 m/s) smoothly clamped by pore-clogging factor
    expression = '2.5e-7 * max(0.0, 1.0 - c_cl / 6100.0)^2'
  []
  [v_evap_vec_mat]
    type = ADCoupledGradientMaterial
    coupled_variable = x_coord
    scalar_property_factor = v_evap_eff
    gradient_material_name = v_evap_vec
  []
[]

[BCs]
  [cl_left_supply]
    type = ADDirichletBC
    variable = c_cl
    boundary = left
    value = 513.0
  []
[]

[Postprocessors]
  [max_c_cl]
    type = NodalExtremeValue
    variable = c_cl
    value_type = max
  []
  [surface_c_cl]
    type = SideAverageValue
    variable = c_cl
    boundary = right
  []
  [avg_c_cl]
    type = ElementAverageValue
    variable = c_cl
  []
  [min_porosity_open]
    type = ElementExtremeValue
    variable = porosity_open
    value_type = min
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'c_cl porosity_open'
    start_point = '0.0 0.002 0.0'
    end_point = '0.04 0.002 0.0'
    num_points = 81
    sort_by = x
    execute_on = 'FINAL'
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_rel_tol = 1e-9
  nl_abs_tol = 1e-13
  nl_max_its = 30
  dt = 43200
  end_time = 2592000
[]

[Outputs]
  exodus = true
  csv = true
  [profile_csv]
    type = CSV
    execute_on = 'FINAL'
    show = 'profile'
  []
[]
