// Every machine has to work out exactly the same ice, so the core must not be compiled with "fast" floating point.
// Unreal does that by default. Each .cpp of the core therefore starts with this file and ends with FpStrictEnd.h.
// No include guard on purpose.
// Two places escape it: templates and lambdas with `auto` parameters (compiled at the end of the file, after FpStrictEnd.h), and
// functions written out in headers. So no arithmetic with floating point numbers in those.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma float_control(precise, on, push)
#pragma fp_contract(off)
#elif defined(__clang__)
#pragma float_control(push)
#pragma float_control(precise, on)
#pragma clang fp contract(off)
#endif
