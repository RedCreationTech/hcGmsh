[DiracKernels]
  [Force-1_cf_1]
    type = FunctionDiracSource
    block = RIGHT.BODY
    function = gmp_cf_1
    point = '2.2204460492503131e-16 2 0'
    point_not_found_behavior = ERROR
    variable = disp_x
  []
  [Force-1_cf_2]
    type = FunctionDiracSource
    block = RIGHT.BODY
    function = gmp_cf_1
    point = '3.3306690738754696e-16 3 0'
    point_not_found_behavior = ERROR
    variable = disp_x
  []
  [Force-1_cf_3]
    type = FunctionDiracSource
    block = RIGHT.BODY
    function = gmp_cf_1
    point = '-0.99999999999999978 2 0'
    point_not_found_behavior = ERROR
    variable = disp_x
  []
  [Force-2_cf_1]
    type = FunctionDiracSource
    block = RIGHT.BODY
    function = gmp_cf_2
    point = '2.2204460492503131e-16 2 0'
    point_not_found_behavior = ERROR
    variable = disp_z
  []
  [Force-2_cf_2]
    type = FunctionDiracSource
    block = RIGHT.BODY
    function = gmp_cf_2
    point = '3.3306690738754696e-16 3 0'
    point_not_found_behavior = ERROR
    variable = disp_z
  []
  [Force-2_cf_3]
    type = FunctionDiracSource
    block = RIGHT.BODY
    function = gmp_cf_2
    point = '-0.99999999999999978 2 0'
    point_not_found_behavior = ERROR
    variable = disp_z
  []
[]
[BCs]
  [BC-1-U1]
    type = DirichletBC
    boundary = TOP
    value = 0
    variable = disp_x
  []
  [BC-1-U2]
    type = DirichletBC
    boundary = TOP
    value = 0
    variable = disp_y
  []
  [BC-1-U3]
    type = DirichletBC
    boundary = TOP
    value = 0
    variable = disp_z
  []
  [BC-2-U1]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_x
  []
  [BC-2-U2]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_y
  []
  [BC-2-U3]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_z
  []
[]
[Functions]
  [gmp_cf_1]
    type = PiecewiseLinear
    x = '0 1'
    y = '90 90'
  []
  [gmp_cf_2]
    type = ParsedFunction
    expression = 'if((t-(-1))<(0.5),(-10),(-10)+(-40)*sin(1.5707963267948966*((t-(-1))-(0.5)))*sin(3.1415926535897931*((t-(-1))-(0.5))))'
  []
  [Beat]
    type = ParsedFunction
    expression = 'if(t<(0.5),(0.25),(0.25)+(1)*sin(1.5707963267948966*(t-(0.5)))*sin(3.1415926535897931*(t-(0.5))))'
  []
  [Fade]
    type = ParsedFunction
    expression = 'if(t<(0.25),(0),(0)+(1)*exp(-(t-(0.25))/1))'
  []
  [Wave]
    type = ParsedFunction
    expression = 'if(t<(0.5),(0.25),(0.25)+(0.5)*cos(3.1415926535897931*(t-(0.5)))+(0.5)*sin(3.1415926535897931*(t-(0.5)))+(0)*cos(6.2831853071795862*(t-(0.5)))+(0.125)*sin(6.2831853071795862*(t-(0.5))))'
  []
  [Check]
    type = ParsedFunction
    expression = 'if(t<(0),(0),(0)+(1)*cos(2*(t-(0)))+(0)*sin(2*(t-(0)))+(-0.25)*cos(4*(t-(0)))+(0.5)*sin(4*(t-(0))))'
  []
  [gmp_preview_1]
    type = PiecewiseLinear
    x = '0 1'
    y = '0.75 0.75'
  []
  [gmp_preview_2]
    type = ParsedFunction
    expression = 'if((t-(-1))<(0.5),(0.25),(0.25)+(1)*sin(1.5707963267948966*((t-(-1))-(0.5)))*sin(3.1415926535897931*((t-(-1))-(0.5))))'
  []
[]
