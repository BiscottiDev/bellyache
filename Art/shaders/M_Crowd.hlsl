//! model DefaultLit
//! flags instanced worldnormal
//! in N VertexNormal
//! in C Colour
//! in Mask ColourAlpha
//! in Rnd InstRandom
//! in Tm Time
//! in LP Local
//! param Lamps vector 0,0,0,0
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
float3 glow = Base * (AmbSky.rgb * 0.06 + Lamps.rgb * (0.35 + 0.45 * saturate(Nrm.z)));
if (Lamps.a > 0.01)
{
	// somebody takes a picture. Nothing will be seen on it but the back of a head
	float beat = floor(Tm * 7.0 + Rnd * 50.0), who = frac(sin(beat * 12.9898 + Rnd * 7823.3) * 43758.5453);
	glow += step(0.9965, who) * smoothstep(0.34, 0.12, abs(LP.z * 0.01 - 0.62)) * Lamps.a * 26.0;
	// and one in five waves something that glows
	float stick = step(0.80, frac(Rnd * 17.3)) * smoothstep(0.055, 0.03, abs(LP.y * 0.01 - 0.30)) * step(0.40, LP.z * 0.01);
	glow += stick * lerp(float3(0.1, 1.0, 0.5), float3(1.0, 0.15, 0.7), step(0.5, frac(Rnd * 91.3))) * Lamps.a * 2.2;
}
return glow;
//! vertex
//! in Rnd InstRandom
//! in Tm Time
//! in L Local
//! param Cheer scalar 0.35
//! global Beat
// up and down, everybody in their own time. The louder it gets, the higher
float t = Tm * (4.6 + 2.2 * frac(Rnd * 5.3)) + Rnd * 60.0, up = max(0.0, sin(t));
// with music half of them jump on one beat and the other half on the next. Some are always a bit late
float two = frac((Tm * Beat.y + Beat.x) * 0.5 + 0.5 * step(0.5, frac(Rnd * 23.9)) - 0.05 * frac(Rnd * 7.7));
up = lerp(up, max(0.0, sin(two * 6.28318)), saturate(Beat.z) * step(frac(Rnd * 57.3), 0.85));
float who = step(frac(Rnd * 91.7), 0.35 + Cheer * 0.65);
float lean = sin(t * 0.5 + Rnd * 9.0) * L.z * 0.10;
return float3(lean, lean * 0.6, up * up * 34.0) * Cheer * who + float3(sin(Tm * 1.1 + Rnd * 40.0) * L.z * 0.03, 0.0, 0.0);