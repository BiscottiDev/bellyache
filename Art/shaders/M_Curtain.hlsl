//! model Unlit
//! blend Additive
//! flags twosided nofog worldnormal
//! in N VertexNormal
//! in V View
//! in Q UV 0
//! in K UV 1
//! in C Colour
//! in SD SceneDepth
//! in PD PixelDepth
//! in Tm Time
//! param Show scalar 1
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global Beat
#include "common.hlsl"
// Northern lights one can drive through. Q: metres along the curtain, height 0..1. K: how tall it is, which one. C.g: 0 where it ends
float t = Tm, id = K.y, up = saturate(Q.y), along = Q.x;
float a1 = Noise3.SampleLevel(Noise3Sampler, float3(along * 0.0040 + id * 0.37, 0.13 + t * 0.0090, 0.62), 0).b;
float a2 = Noise3.SampleLevel(Noise3Sampler, float3(along * 0.0170 + 0.4, 0.71 - t * 0.0170, 0.18 + id * 0.11), 0).b;
float a3 = Noise3.SampleLevel(Noise3Sampler, float3(along * 0.0620 - 0.2, 0.33 + t * 0.0260, 0.44 + id * 0.07), 0).b;
float rays = smoothstep(0.34, 0.68, a1 * 0.34 + a2 * 0.38 + a3 * 0.28), high = lerp(0.26, 0.92, rays * (0.55 + 0.45 * smoothstep(0.35, 0.65, a1)));
float tall = smoothstep(0.0, 0.030, up) * exp(-up / high * 2.3) * smoothstep(1.0, 0.72, up), seam = smoothstep(0.0, 0.012, up) * exp(-up * 34.0);
// light that runs along it
float wave = 0.40 + 1.05 * smoothstep(0.38, 0.66, Noise3.SampleLevel(Noise3Sampler, float3(along * 0.0011 - t * 0.0120, 0.44 + id * 0.2, 0.05 + t * 0.0030), 0).b);
float3 green = float3(0.05, 1.00, 0.34), cyan = float3(0.04, 0.66, 0.86), violet = float3(0.50, 0.13, 1.00), pink = float3(1.00, 0.16, 0.52);
float3 c = lerp(green, cyan, smoothstep(0.10, 0.34, up));
c = lerp(c, violet, smoothstep(0.22, 0.60, up));
c = lerp(c, pink, smoothstep(0.55, 0.95, up) * 0.55);
c = lerp(c, lerp(violet, pink, 0.4), step(0.66, frac(id * 0.381)) * 0.55 * smoothstep(0.02, 0.20, up));
// from the side one looks through more of it
float3 n = normalize(N), v = normalize(V);
float side = 1.0 / max(abs(dot(n, v)), 0.30);
float soft = saturate((SD - PD) / 900.0) * smoothstep(150.0, 1600.0, PD) * C.g;
return (c * tall * (0.24 + 1.25 * rays) + lerp(green, pink, rays * 0.8) * seam * (0.35 + 1.1 * rays)) * wave * side * soft * Show * (1.0 + 0.24 * Beat.a * exp(-4.0 * frac(Tm * Beat.y + Beat.x))) * 0.62;
//! vertex
//! in Q UV 0
//! in K UV 1
//! in N VertexNormal
//! in Tm Time
// it hangs from nothing, and there is a wind up here that nobody feels
float s = sin(Q.x * 0.021 + Tm * 0.42 + K.y * 2.1) * 5.5 + sin(Q.x * 0.053 - Tm * 0.71 + K.y) * 2.4 + sin(Q.x * 0.0073 + Tm * 0.16) * 11.0;
return float3(N.xy, 0.0) * s * 100.0 * (0.45 + 0.75 * Q.y) + float3(0.0, 0.0, sin(Q.x * 0.013 + Tm * 0.23 + K.y) * 420.0);
