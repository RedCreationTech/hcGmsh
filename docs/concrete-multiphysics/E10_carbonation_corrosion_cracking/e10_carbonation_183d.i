# E10.1 Accelerated 183-Day Concrete Carbonation Reactive Transport
# Coupled CO2 gas diffusion + Ca(OH)2 dissolution/precipitation -> dynamic porosity & diffusivity
# 2D strip: 0.05 m x 0.005 m, nx = 100, ny = 2, exposed at x=0 to 3% CO2 (c_co2 = 1.2 mol/m^3)

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 100
    ny = 2
    xmin = 0.0
    xmax = 0.05
    ymin = 0.0
    ymax = 0.005
  []
[]

[Variables]
  [c_co2]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.0
  []
  [c_ch]
    order = FIRST
    family = LAGRANGE
    initial_condition = 1800.0
  []
[]

[AuxVariables]
  [pH]
    order = CONSTANT
    family = MONOMIAL
  []
  [porosity_aux]
    order = CONSTANT
    family = MONOMIAL
  []
  [D_eff_aux]
    order = CONSTANT
    family = MONOMIAL
  []
  [caco3_frac]
    order = CONSTANT
    family = MONOMIAL
  []
  [is_carbonated]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[AuxKernels]
  [pH_aux]
    type = ParsedAux
    variable = pH
    coupled_variables = 'c_ch'
    expression = '8.3 + 4.3 * max(c_ch, 0.0) / (max(c_ch, 0.0) + 90.0)'
    execute_on = 'initial timestep_end'
  []
  [por_aux]
    type = ADMaterialRealAux
    variable = porosity_aux
    property = porosity
    execute_on = 'initial timestep_end'
  []
  [deff_aux]
    type = ADMaterialRealAux
    variable = D_eff_aux
    property = D_eff
    execute_on = 'initial timestep_end'
  []
  [caco3_aux]
    type = ParsedAux
    variable = caco3_frac
    coupled_variables = 'c_ch'
    expression = 'max(0.0, min(1.0, (1800.0 - c_ch) / 1800.0))'
    execute_on = 'initial timestep_end'
  []
  [carb_flag_aux]
    type = ParsedAux
    variable = is_carbonated
    coupled_variables = 'pH'
    expression = 'if(pH < 9.5, 1.0, 0.0)'
    execute_on = 'initial timestep_end'
  []
[]

[Kernels]
  [co2_td]
    type = ADTimeDerivative
    variable = c_co2
  []
  [co2_diff]
    type = ADMatDiffusion
    variable = c_co2
    diffusivity = D_eff
  []
  [co2_sink]
    type = ADMatBodyForce
    variable = c_co2
    material_property = neg_R_carb
  []
  [ch_td]
    type = ADTimeDerivative
    variable = c_ch
  []
  [ch_sink]
    type = ADMatBodyForce
    variable = c_ch
    material_property = neg_R_carb
  []
[]

[Materials]
  [porosity_mat]
    type = ADParsedMaterial
    property_name = porosity
    coupled_variables = 'c_ch'
    # Molar volume increase reduces porosity monotonically from 0.15 down toward 0.11 (floor 0.06)
    expression = 'max(0.06, 0.15 - 2.2e-5 * max(0.0, 1800.0 - c_ch))'
  []
  [deff_mat]
    type = ADParsedMaterial
    property_name = D_eff
    material_property_names = 'porosity'
    # Millington-Quirk / Archie feedback with porosity clogging
    expression = '2.5e-7 * (porosity / 0.15)^3'
  []
  [rxn_mat]
    type = ADParsedMaterial
    property_name = neg_R_carb
    coupled_variables = 'c_co2 c_ch'
    # ADMatBodyForce adds -material_property * test, so neg_R_carb = -R_carb gives +R_carb sink in residual
    expression = '-(2.0e-4 * max(c_co2, 0.0) * max(c_ch, 0.0) / (max(c_ch, 0.0) + 50.0))'
  []
[]

[BCs]
  [co2_left]
    type = ADDirichletBC
    variable = c_co2
    boundary = left
    value = 1.2
  []
[]

[Postprocessors]
  [carb_area]
    type = ElementIntegralVariablePostprocessor
    variable = is_carbonated
  []
  [carb_depth_mm]
    type = ParsedPostprocessor
    pp_names = 'carb_area'
    expression = 'carb_area / 0.005 * 1000.0'
  []
  [min_porosity]
    type = ElementExtremeValue
    variable = porosity_aux
    value_type = min
  []
  [min_pH]
    type = ElementExtremeValue
    variable = pH
    value_type = min
  []
  [avg_caco3_frac]
    type = ElementAverageValue
    variable = caco3_frac
  []
  [surface_pH]
    type = SideAverageValue
    variable = pH
    boundary = left
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'c_co2 c_ch pH porosity_aux D_eff_aux caco3_frac'
    start_point = '0.0 0.0025 0.0'
    end_point = '0.05 0.0025 0.0'
    num_points = 101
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
  nl_rel_tol = 1e-8
  nl_abs_tol = 1e-9
  nl_max_its = 30
  dt = 316224
  end_time = 15811200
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
