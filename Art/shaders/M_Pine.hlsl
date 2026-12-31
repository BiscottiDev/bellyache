//! model DefaultLit
//! flags instanced worldnormal
//! in N VertexNormal
//! in C Colour
//! in WP World
//! in Rnd InstRandom
//! param Leaf vector 0,0,0,0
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
float3 v = normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative);
float3 green = lerp(float3(0.030, 0.115, 0.090), float3(0.095, 0.185, 0.075), frac(Rnd * 7.3)) * (0.75 + 0.5 * fine) * (0.65 + 0.5 * C.b);
// some of them are in blossom. Leaf.a: how many
float bloom = step(frac(Rnd * 5.71 + 0.13), Leaf.a) * step(0.001, Leaf.a);
green = lerp(green, Leaf.rgb * (0.55 + 0.75 * fine) * (0.75 + 0.5 * C.b), bloom);
float3 wood = float3(0.095, 0.060, 0.040) * (0.7 + 0.6 * fine);
float snow = smoothstep(0.12, 0.56, n.z + (lump - 0.5) * 0.55 + (Rnd - 0.5) * 0.24 + C.b * 0.06 - bloom * 0.22) * C.r;
Base = lerp(lerp(wood, green, C.r), float3(0.86, 0.91, 0.98), snow);
Rough = lerp(0.80, 0.82, snow); Spec = 0.25; Occ = lerp(C.g, 1.0, 0.25);
Nrm = normalize(n + (float3(lump, fine, lump * 0.5 + fine * 0.5) - 0.5) * 0.5);
// needles let light through, snow holds it for a while
float toSun = dot(Nrm, SunDir.xyz), soft = saturate((toSun + 0.5) / 1.5) - saturate(toSun), rim = pow(1.0 - saturate(dot(n, v)), 3.0) * saturate(dot(-v, SunDir.xyz) * 0.6 + 0.4);
return (snow * float3(0.52, 0.72, 1.0) * AmbSky.rgb * 0.24 + SunCol.rgb * soft * lerp(green * 1.6, float3(0.50, 0.62, 0.78), snow) * 0.45 + (AmbSky.rgb * 0.35 + SunCol.rgb * 0.5) * rim * lerp(green * 3.0, 0.45, snow)) * C.g;
//! vertex
//! in C Colour
//! in Rnd InstRandom
//! in Tm Time
// the wind goes through all of them, but not at the same moment
float k = C.b * C.b;
return float3(sin(Tm * 0.9 + Rnd * 31.0) * 9.0 + sin(Tm * 2.3 + Rnd * 57.0) * 3.0, cos(Tm * 0.7 + Rnd * 23.0) * 7.0, 0.0) * k;