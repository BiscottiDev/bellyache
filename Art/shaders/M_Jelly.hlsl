//! model DefaultLit
//! flags instanced worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in C Colour
//! in AO ColourAlpha
//! in L Local
//! param State vector 0,1,0,0 [prim 0]
//! param Tint vector 1,0.4,0.6,1 [prim 4]
//! global SunDir SunCol AmbSky AmbGround
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// clear, wobbly, lit from inside: light that enters at the back leaves at the front
float3 n = normalize(N), v = normalize(V);
float3 tint = T.Srgb(lerp(C, C * Tint.rgb, Tint.a));
float f = pow(1.0 - saturate(dot(n, v)), 3.0);
float through = pow(saturate(dot(-v, normalize(SunDir.xyz + n * 0.35))), 3.0);
float wrap = saturate(dot(n, SunDir.xyz) * 0.5 + 0.5);
float3 deep = tint * tint * 1.25;
float3 inside = deep * (AmbSky.rgb * 0.70 + AmbGround.rgb * 0.35 + SunCol.rgb * wrap * 0.42);
inside += tint * SunCol.rgb * (through * 1.1 + 0.10);
float bub = smoothstep(0.80, 0.86, T.Noise(L * 0.55));
inside += tint * bub * 0.10;
Base = deep * 0.10;
Rough = 0.10;
Spec = 0.6;
Occ = AO * State.y;
Nrm = n;
return (inside * lerp(0.55, 1.0, AO) + lerp(tint, 1.0, 0.5) * AmbSky.rgb * f * 0.55) * State.y + tint * State.w * 1.6;
