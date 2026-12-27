[Functions]
  [gmp_curve_1]
    type = ParsedFunction
    expression = 'if(min(t,1)<(0.5),(0.25),(0.25)+(0.5)*cos(3.1415926535897931*(min(t,1)-(0.5)))+(0.25)*sin(3.1415926535897931*(min(t,1)-(0.5)))+(0)*cos(6.2831853071795862*(min(t,1)-(0.5)))+(0.125)*sin(6.2831853071795862*(min(t,1)-(0.5))))'
  []
  [gmp_cf_1]
    type = ParsedFunction
    expression = 'if(min(t,1)<(0.5),(30),(30)+(60)*cos(3.1415926535897931*(min(t,1)-(0.5)))+(30)*sin(3.1415926535897931*(min(t,1)-(0.5)))+(0)*cos(6.2831853071795862*(min(t,1)-(0.5)))+(15)*sin(6.2831853071795862*(min(t,1)-(0.5))))'
  []
  [gmp_curve_3]
    type = ParsedFunction
    expression = 'if(min((t-(2)),1)<(0.25),(0),(0)+(1)*exp(-(min((t-(2)),1)-(0.25))/0.5))'
  []
  [gmp_cf_2]
    type = ParsedFunction
    expression = 'if(min((t-(2)),1)<(0.25),(0),(0)+(60)*exp(-(min((t-(2)),1)-(0.25))/0.5))'
  []
  [gmp_cf_3]
    type = ParsedFunction
    expression = 'if(t<(0.5),(-10),(-10)+(-20)*sin(1.5707963267948966*(t-(0.5)))*sin(3.1415926535897931*(t-(0.5))))'
  []
  [Beat]
    type = ParsedFunction
    expression = 'if(t<(0.5),(0.25),(0.25)+(0.5)*sin(1.5707963267948966*(t-(0.5)))*sin(3.1415926535897931*(t-(0.5))))'
  []
  [Fade]
    type = ParsedFunction
    expression = 'if(t<(0.25),(0),(0)+(1)*exp(-(t-(0.25))/0.5))'
  []
  [Wave]
    type = ParsedFunction
    expression = 'if(t<(0.5),(0.25),(0.25)+(0.5)*cos(3.1415926535897931*(t-(0.5)))+(0.25)*sin(3.1415926535897931*(t-(0.5)))+(0)*cos(6.2831853071795862*(t-(0.5)))+(0.125)*sin(6.2831853071795862*(t-(0.5))))'
  []
[]
