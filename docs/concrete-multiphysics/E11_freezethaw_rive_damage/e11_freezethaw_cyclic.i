# E11.1 Freeze-Thaw Cyclic Poromechanical Deterioration (10 cycles, +10 C to -20 C)
# 2D concrete block 0.10 m x 0.10 m (nx=16, ny=16), plane strain + MazarsDamage
# Coupled transient heat conduction + pore-ice crystallization expansion + cyclic saturation growth

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 8
    ny = 8
    xmin = 0.0
    xmax = 0.10
    ymin = 0.0
    ymax = 0.10
  []
[]

[Variables]
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 283.15
  []
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  incremental = true
  add_variables = true
  planar_formulation = PLANE_STRAIN
  eigenstrain_names = 'thermal_eigen ft_eigen'
  generate_output = 'stress_xx stress_yy vonmises_stress'
[]

[AuxVariables]
  [cycle_num]
    order = FIRST
    family = LAGRANGE
  []
  [ice_sat]
    order = CONSTANT
    family = MONOMIAL
  []
  [pore_ice_pressure_MPa]
    order = CONSTANT
    family = MONOMIAL
  []
  [damage]
    order = CONSTANT
    family = MONOMIAL
  []
  [E_ratio]
    order = CONSTANT
    family = MONOMIAL
  []
  [k_ratio]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[AuxKernels]
  [cycle_aux]
    type = FunctionAux
    variable = cycle_num
    function = 't / 3600.0'
    execute_on = 'INITIAL TIMESTEP_BEGIN'
  []
  [ice_sat_aux]
    type = ParsedAux
    variable = ice_sat
    coupled_variables = 'T'
    expression = '0.5 * (1.0 - tanh((T - 271.15) / 2.5))'
    execute_on = 'initial timestep_end'
  []
  [ice_p_aux]
    type = ParsedAux
    variable = pore_ice_pressure_MPa
    coupled_variables = 'ice_sat'
    expression = '12.0 * ice_sat'
    execute_on = 'initial timestep_end'
  []
  [dmg_aux]
    type = MaterialRealAux
    variable = damage
    property = damage_index
    execute_on = 'initial timestep_end'
  []
  [e_ratio_aux]
    type = ParsedAux
    variable = E_ratio
    coupled_variables = 'damage'
    expression = '1.0 - damage'
    execute_on = 'initial timestep_end'
  []
  [k_ratio_aux]
    type = ParsedAux
    variable = k_ratio
    coupled_variables = 'damage'
    expression = 'exp(4.0 * damage)'
    execute_on = 'initial timestep_end'
  []
[]

[Kernels]
  [heat_td]
    type = HeatConductionTimeDerivative
    variable = T
    specific_heat = specific_heat
    density_name = density
  []
  [heat_diff]
    type = HeatConduction
    variable = T
    diffusion_coefficient = thermal_conductivity
  []
[]

[Functions]
  [t_ambient]
    type = ParsedFunction
    expression = '268.15 + 15.0 * cos(2.0 * 3.141592653589793 * t / 3600.0)'
  []
[]

[BCs]
  [fix_bottom]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0.0
  []
  [fix_left]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0.0
  []
  [conv_all]
    type = ConvectiveFluxFunction
    variable = T
    boundary = 'left right top bottom'
    coefficient = 80.0
    T_infinity = t_ambient
  []
[]

[Materials]
  [thermal_props]
    type = GenericConstantMaterial
    prop_names = 'thermal_conductivity specific_heat density'
    prop_values = '1.8 900.0 2350.0'
  []
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 32e9
    poissons_ratio = 0.2
  []
  [thermal_eigen]
    type = ComputeThermalExpansionEigenstrain
    eigenstrain_name = thermal_eigen
    temperature = T
    stress_free_temperature = 283.15
    thermal_expansion_coeff = 1.0e-5
  []
  [ft_vol_mat]
    type = ParsedMaterial
    property_name = ft_vol_strain
    coupled_variables = 'T cycle_num'
    # Pore-ice crystallization expansion (~50 ue/cycle baseline) amplified across all 10 cycles
    expression = '9.0e-5 * (0.5 * (1.0 - tanh((T - 271.15) / 2.5))) * (1.0 + 0.22 * cycle_num)'
  []
  [ft_eigen]
    type = ComputeVolumetricEigenstrain
    eigenstrain_name = ft_eigen
    volumetric_materials = ft_vol_strain
    args = 'T cycle_num'
  []
  [mazars]
    type = MazarsDamage
    tensile_strength = 3.0e6
    a_t = 0.85
    b_t = 12000.0
    a_c = 1.0
    b_c = 1200.0
  []
  [stress]
    type = ComputeDamageStress
    damage_model = mazars
  []
[]

[Postprocessors]
  [avg_damage]
    type = ElementAverageValue
    variable = damage
  []
  [max_damage]
    type = ElementExtremeValue
    variable = damage
    value_type = max
  []
  [avg_E_ratio]
    type = ElementAverageValue
    variable = E_ratio
  []
  [min_E_ratio]
    type = ElementExtremeValue
    variable = E_ratio
    value_type = min
  []
  [avg_k_ratio]
    type = ElementAverageValue
    variable = k_ratio
  []
  [center_T]
    type = PointValue
    variable = T
    point = '0.05 0.05 0'
  []
  [surface_T]
    type = SideAverageValue
    variable = T
    boundary = left
  []
  [max_ice_pressure_MPa]
    type = ElementExtremeValue
    variable = pore_ice_pressure_MPa
    value_type = max
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'PJFNK'
  line_search = 'bt'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_rel_tol = 1e-4
  nl_abs_tol = 5.0
  nl_max_its = 40
  dt = 450.0
  dtmin = 30.0
  dtmax = 450.0
  end_time = 18000.0
  [TimeStepper]
    type = IterationAdaptiveDT
    dt = 450.0
    optimal_iterations = 8
    iteration_window = 3
    growth_factor = 1.5
    cutback_factor = 0.5
  []
[]

[Outputs]
  exodus = true
  csv = true
[]
