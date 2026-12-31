//! model DefaultLit
//! flags instanced worldnormal
//! in N VertexNormal
//! in C Colour
//! in Mask ColourAlpha
//! in Rnd InstRandom
//! global SunDir SunCol AmbSky AmbGround
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Nrm float3 Normal
#include "common.hlsl"
// Hundreds of penguins who paid for a seat and do not use it. Alpha of the colour: 1 as painted, 0.5 the feathers of this one, 0 its scarf
static const float3 Coats[6] = { float3(0.016, 0.022, 0.040), float3(0.030, 0.036, 0.055), float3(0.020, 0.050, 0.110), float3(0.075, 0.030, 0.026), float3(0.020, 0.065, 0.055), float3(0.050, 0.050, 0.060) };
static const float3 Scarves[6] = { float3(0.70, 0.045, 0.030), float3(0.85, 0.45, 0.02), float3(0.04, 0.24, 0.72), float3(0.75, 0.75, 0.72), float3(0.06, 0.46, 0.16), float3(0.52, 0.06, 0.42) };
int a = (int)(frac(Rnd * 13.7) * 5.99), b = (int)(frac(Rnd * 37.1) * 5.99);
float3 c = C * C;
Base = Mask > 0.75 ? c : Mask > 0.25 ? Coats[a] : Scarves[b];
Rough = 0.72; Spec = 0.35; Nrm = normalize(N);
return Base * AmbSky.rgb * 0.06;
//! vertex
//! in Rnd InstRandom
//! in Tm Time
//! in L Local
//! param Cheer scalar 0.35
// up and down, everybody in their own time. The louder it gets, the higher
float t = Tm * (4.6 + 2.2 * frac(Rnd * 5.3)) + Rnd * 60.0, up = max(0.0, sin(t));
float who = step(frac(Rnd * 91.7), 0.35 + Cheer * 0.65);
float lean = sin(t * 0.5 + Rnd * 9.0) * L.z * 0.10;
return float3(lean, lean * 0.6, up * up * 34.0) * Cheer * who + float3(sin(Tm * 1.1 + Rnd * 40.0) * L.z * 0.03, 0.0, 0.0);