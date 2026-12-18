target triple = "dadao-unknown-elf"
define float @rf(float %a, float %b) { %r = call float @llvm.dadao.remainder.f32(float %a, float %b) 
 ret float %r }
define double @rd(double %a, double %b) { %r = call double @llvm.dadao.remainder.f64(double %a, double %b) 
 ret double %r }
declare float @llvm.dadao.remainder.f32(float, float)
declare double @llvm.dadao.remainder.f64(double, double)
