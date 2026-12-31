//! model DefaultLit
//! flags instanced worldnormal
//! in N VertexNormal
//! in C Colour
//! in WP World
//! in Rnd InstRandom
//! global SunDir SunCol AmbSky AmbGround
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// A tree that has seen many winters. C: r 0 wood .. 1 needles, g how much light gets there, b how high, 0..1
float3 P = WSDemote(WP) * 0.01, n = normalize(N);
float px = max(length(ddx(P)), length(ddy(P))), near = saturate(1.3 - px * 9.0);
float lump = lerp(0.5, T.Noise(P * 2.7), near), fine = lerp(0.5, T.Noise(P * 11.0), near);
float3 green = lerp(float3(0.012, 0.040, 0.034), float3(0.035, 0.075, 0.045), frac(Rnd * 7.3)) * (0.7 + 0.6 * fine);
float3 wood = float3(0.075, 0.048, 0.032) * (0.7 + 0.6 * fine);
float snow = smoothstep(0.22, 0.52, n.z + (lump - 0.5) * 0.7 + (Rnd - 0.5) * 0.25) * C.r;
Base = lerp(lerp(wood, green, C.r), float3(0.82, 0.87, 0.95), snow);
Rough = lerp(0.85, 0.80, snow); Spec = 0.2; Occ = C.g;
Nrm = normalize(n + (float3(lump, fine, lump * 0.5 + fine * 0.5) - 0.5) * 0.6);
return snow * float3(0.60, 0.74, 0.96) * AmbSky.rgb * 0.22 * C.g;
//! vertex
//! in C Colour
//! in Rnd InstRandom
//! in Tm Time
// the wind goes through all of them, but not at the same moment
float k = C.b * C.b;
return float3(sin(Tm * 0.9 + Rnd * 31.0) * 9.0 + sin(Tm * 2.3 + Rnd * 57.0) * 3.0, cos(Tm * 0.7 + Rnd * 23.0) * 7.0, 0.0) * k;