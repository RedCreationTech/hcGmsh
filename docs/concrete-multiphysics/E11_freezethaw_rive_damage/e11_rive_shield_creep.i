# E11.2b Nuclear Biological Shield Wall Fast-Neutron RIVE Swelling + Aging Creep Relaxation
# Identical geometry/fluence/BCs to nocreep, adding ConcreteLogarithmicCreepModel (time in days)

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 50
    ny = 8
    xmin = 0.0
    xmax = 1.0
    ymin = 0.0
    ymax = 0.4
  []
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  add_variables = true
  planar_formulation = PLANE_STRAIN
  eigenstrain_names = rive_eigen
  generate_output = 'stress_xx stress_yy vonmises_stress'
[]

[AuxVariables]
  [fluence]
    order = FIRST
    family = LAGRANGE
  []
  [rive_vol_aux]
    order = CONSTANT
    family = MONOMIAL
  []
  [rh]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.75
  []
[]

[AuxKernels]
  [fluence_aux]
    type = FunctionAux
    variable = fluence
    function = '(t / 14600.0) * exp(-x / 0.14)'
    execute_on = 'INITIAL TIMESTEP_BEGIN'
  []
  [rive_aux]
    type = MaterialRealAux
    variable = rive_vol_aux
    property = rive_vol
    execute_on = 'initial timestep_end'
  []
[]

[BCs]
  [bot_y]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0.0
  []
  [top_y]
    type = DirichletBC
    variable = disp_y
    boundary = top
    value = 0.0
  []
  [outer_x]
    type = DirichletBC
    variable = disp_x
    boundary = right
    value = 0.0
  []
[]

[Materials]
  [rive_mat]
    type = ParsedMaterial
    property_name = rive_vol
    coupled_variables = 'fluence'
    expression = '0.012 * (1.0 - exp(-fluence / 0.35)) / (1.0 + 2.5 * exp(-fluence / 0.35))'
  []
  [rive_eigen]
    type = ComputeVolumetricEigenstrain
    eigenstrain_name = rive_eigen
    volumetric_materials = rive_vol
    args = 'fluence'
  []
  [logcreep]
    type = ConcreteLogarithmicCreepModel
    youngs_modulus = 35e9
    poissons_ratio = 0.2
    recoverable_youngs_modulus = 45e9
    recoverable_viscosity = 4.0
    long_term_viscosity = 6.0
    long_term_characteristic_time = 2.0
    humidity = rh
    drying_creep_viscosity = 40.0
  []
  [stress]
    type = ComputeLinearViscoelasticStress
  []
[]

[UserObjects]
  [visco_update]
    type = LinearViscoelasticityManager
    viscoelastic_model = logcreep
  []
[]

[Postprocessors]
  [min_syy]
    type = ElementExtremeValue
    variable = stress_yy
    value_type = min
  []
  [min_stress_yy_MPa]
    type = ParsedPostprocessor
    pp_names = 'min_syy'
    expression = 'min_syy / 1e6'
  []
  [max_syy]
    type = ElementExtremeValue
    variable = stress_yy
    value_type = max
  []
  [max_stress_yy_MPa]
    type = ParsedPostprocessor
    pp_names = 'max_syy'
    expression = 'max_syy / 1e6'
  []
  [max_vm]
    type = ElementExtremeValue
    variable = vonmises_stress
    value_type = max
  []
  [max_vonmises_MPa]
    type = ParsedPostprocessor
    pp_names = 'max_vm'
    expression = 'max_vm / 1e6'
  []
  [inner_stress_yy_MPa]
    type = PointValue
    variable = stress_yy
    point = '0.05 0.20 0'
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'fluence stress_yy stress_xx rive_vol_aux'
    start_point = '0.0 0.20 0.0'
    end_point = '1.0 0.20 0.0'
    num_points = 51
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
  solve_type = 'PJFNK'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_rel_tol = 1e-8
  nl_abs_tol = 1e-6
  nl_max_its = 40
  dt = 365.0
  end_time = 14600.0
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
