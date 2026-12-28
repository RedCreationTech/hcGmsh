# E8 Rebar-Concrete ADRebarBondSlipConstraint Pullout (45 deg)
[Mesh]
  [meshfile]
    type = FileMeshGenerator
    file = RCBeam_test_mesh.e
  []
  [rotate]
    type = TransformGenerator
    input = meshfile
    transform = 'rotate'
    vector_value = '45 0 0'
  []
[]

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Physics]
  [SolidMechanics/QuasiStatic/Concrete_block]
    block = 1
    strain = small
    incremental = true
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
  [area]
    order = CONSTANT
    family = MONOMIAL
  []
  [axial_stress]
    order = CONSTANT
    family = MONOMIAL
  []
  [axial_total_stretch]
    order = CONSTANT
    family = MONOMIAL
  []
  [output_axial_slipx]
  []
  [output_axial_forcex]
  []
  [output_axial_plastic_slipx]
  []
  [output_axial_slipy]
  []
  [output_axial_forcey]
  []
  [output_axial_plastic_slipy]
  []
[]

[AuxKernels]
  [area]
    type = ConstantAux
    block = '2'
    variable = area
    value = 2.00e-4
    execute_on = 'initial timestep_begin'
  []
  [axial_stress]
    type = MaterialRealAux
    block = '2'
    variable = axial_stress
    property = axial_stress
  []
  [axial_total_stretch]
    type = MaterialRealAux
    block = '2'
    property = total_stretch
    variable = axial_total_stretch
  []
[]

[Constraints]
  [rebar_x]
    type = ADRebarBondSlipConstraint
    secondary = 2
    primary = 1
    penalty = 1e10
    variable = 'disp_x'
    primary_variable = 'disp_x'
    max_bond_stress = 1e6
    transitional_slip_value = 5e-5
    rebar_radius = 2.00e-4
    formulation = PENALTY
    bondslip_model = concrete_rebar_model
    output_axial_slip = output_axial_slipx
    output_axial_force = output_axial_forcex
    output_axial_plastic_slip = output_axial_plastic_slipx
  []
  [rebar_y]
    type = ADRebarBondSlipConstraint
    secondary = 2
    primary = 1
    penalty = 1e10
    variable = 'disp_y'
    primary_variable = 'disp_y'
    max_bond_stress = 1e6
    transitional_slip_value = 5e-5
    rebar_radius = 2.00e-4
    formulation = PENALTY
    bondslip_model = concrete_rebar_model
    output_axial_slip = output_axial_slipy
    output_axial_force = output_axial_forcey
    output_axial_plastic_slip = output_axial_plastic_slipy
  []
[]

[Functions/loading]
  type = PiecewiseLinear
  x = '0 10 20 30'
  y = '0 ${fparse 0.00008/sqrt(2)} ${fparse -0.0001/sqrt(2)} 0.0'
[]

[BCs]
  [loading_x]
    type = FunctionDirichletBC
    variable = disp_x
    boundary = '102'
    function = loading
  []
  [loading_y]
    type = FunctionDirichletBC
    variable = disp_y
    boundary = '102'
    function = loading
  []
  [left_support_x]
    type = DirichletBC
    variable = disp_x
    boundary = '100'
    value = 0
  []
  [left_support_y]
    type = DirichletBC
    variable = disp_y
    boundary = '100'
    value = 0
  []
[]

[Materials]
  [Cijkl_concrete]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 500e6
    poissons_ratio = 0.2
    block = '1'
  []
  [stress]
    type = ComputeFiniteStrainElasticStress
    block = '1'
  []
  [truss]
    type = LinearElasticTruss
    block = '2'
    youngs_modulus = 2e11
  []
[]

[Postprocessors]
  [stress_xx]
    type = ElementAverageValue
    variable = stress_xx
    block = '1'
  []
  [axial_stress]
    type = ElementAverageValue
    variable = axial_stress
    block = '2'
  []
  [node_slipx]
    type = NodalVariableValue
    variable = output_axial_slipx
    nodeid = 152
  []
  [node_forcex]
    type = NodalVariableValue
    variable = output_axial_forcex
    nodeid = 152
  []
  [node_plastic_slipx]
    type = NodalVariableValue
    variable = output_axial_plastic_slipx
    nodeid = 152
  []
  [node_slipy]
    type = NodalVariableValue
    variable = output_axial_slipy
    nodeid = 152
  []
[]

[Preconditioning/SMP]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  nl_max_its = 20
  nl_abs_tol = 1e-8
  nl_rel_tol = 1e-6
  line_search = none
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  end_time = 30
  dt = 0.5
[]

[Outputs]
  exodus = true
  csv = true
[]
