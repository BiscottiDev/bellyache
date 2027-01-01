//! model DefaultLit
//! flags instanced worldnormal twosided
//! in N VertexNormal
//! in Side Side
//! in V View
//! in C Colour
//! in WP World
//! in Rnd InstRandom
//! in Tm Time
//! param Look vector 0,0,0,0
//! param Hue vector 0.3,0.3,0.3,1
//! param Hue2 vector 0.6,0.6,0.6,1
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global SunDir SunCol AmbSky AmbGround
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// What lies around or grows where there are no trees. C: r which part, g how much light gets there, b how high, 0..1
// Look: x 0 stone, 1 ice (part 0) and crystals (part 1), 2 kelp (part 0) and coral (part 1); y how much it shines at night, z how much has settled on it
float3 P = WSDemote(WP) * 0.01, n = normalize(N) * (Side < 0.0 ? -1.0 : 1.0), v = normalize(V);
float px = max(length(ddx(P)), length(ddy(P))), near = saturate(1.3 - px * 7.0), night = 1.0 - AmbSky.a;
float4 some = Noise3.SampleLevel(Noise3Sampler, P * 0.11, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.61, 0);
float3 glow = 0.0;
int kind = (int)(Look.x + 0.5);
Occ = lerp(C.g, 1.0, 0.25); Nrm = n; Rough = 0.8; Spec = 0.3;
if (kind == 0)
{
	Base = Hue.rgb * (0.62 + 0.45 * frac(Rnd * 7.3)) * (0.55 + 0.6 * some.r + 0.5 * (fine.g - 0.5) * near);
	Nrm = normalize(n + (some.rgb - 0.5) * 0.5 + (fine.rgb - 0.5) * 0.5 * near);
	float lies = smoothstep(0.50, 0.85, n.z + (some.g - 0.5) * 0.6) * Look.z;
	Base = lerp(Base, Hue2.rgb * (0.85 + 0.3 * fine.r), lies);
	Rough = lerp(0.82, 0.88, lies);
	// some of them came out of the fire not long ago
	float hot = Look.y * step(frac(Rnd * 5.71), 0.30) * smoothstep(0.50, 0.0, C.b + (some.b - 0.5) * 0.4) * smoothstep(0.52, 0.62, fine.b + (some.r - 0.5) * 0.4);
	glow = Base * AmbSky.rgb * 0.08 + float3(1.0, 0.17, 0.02) * hot * lerp(3.0, 1.3, night);
}
else if (kind == 1)
{
	float which = frac(Rnd * 7.31);
	float3 c = lerp(Hue.rgb, Hue2.rgb, smoothstep(0.35, 0.65, which));
	float inner = Noise3.SampleLevel(Noise3Sampler, P * 0.42 - v * 0.20, 0).r, f = pow(1.0 - saturate(dot(n, v)), 3.0), through = pow(saturate(dot(-v, normalize(SunDir.xyz + n * 0.3))), 3.0);
	if (C.r < 0.5)
	{
		float3 ice = lerp(Hue.rgb * Hue.rgb * 0.7, lerp(Hue.rgb, 1.0, 0.45), saturate(inner * 1.1 - 0.1));
		float frost = smoothstep(0.35, 0.8, n.z + (some.r - 0.5) * 0.8);
		Base = lerp(ice, float3(0.80, 0.88, 0.95), frost * 0.8); Rough = lerp(0.18, 0.7, frost); Spec = 0.55;
		glow = ice * (AmbSky.rgb * 0.42 + SunCol.rgb * (0.12 + through)) * (0.4 + 0.6 * C.g);
	}
	else
	{
		Base = c * (0.28 + 0.45 * inner); Rough = 0.07; Spec = 0.72;
		glow = c * ((AmbSky.rgb * 0.5 + SunCol.rgb * (0.10 + through)) * (0.35 + 0.8 * inner) + Look.y * (0.14 + 0.40 * night) * (0.30 + 0.9 * inner + 0.8 * C.b) * (1.0 + 0.22 * sin(Tm * 0.8 + Rnd * 40.0))) + lerp(c, 1.0, 0.4) * f * AmbSky.rgb * 0.7;
	}
}
else
{
	Nrm = normalize(n + (fine.rgb - 0.5) * 0.4 * near);
	if (C.r < 0.5)
	{
		float3 c = lerp(Hue.rgb, Hue2.rgb, frac(Rnd * 3.7)) * (0.55 + 0.6 * C.b) * (0.8 + 0.4 * fine.r);
		Base = c; Rough = 0.55; Spec = 0.35;
		glow = c * (AmbSky.rgb * 0.40 + SunCol.rgb * (0.30 + 0.5 * pow(saturate(dot(-v, SunDir.xyz)), 2.0))) * C.g + float3(0.04, 0.9, 0.65) * Look.y * night * pow(C.b, 3.0) * 0.12;
	}
	else
	{
		float h = frac(Rnd * 9.17);
		float3 c = h < 0.25 ? float3(0.80, 0.10, 0.24) : h < 0.45 ? float3(0.95, 0.38, 0.05) : h < 0.65 ? float3(0.42, 0.12, 0.72) : h < 0.82 ? float3(0.90, 0.72, 0.14) : float3(0.10, 0.52, 0.62);
		float tip = smoothstep(0.55, 1.0, C.b + (fine.g - 0.5) * 0.3);
		Base = lerp(c * 0.55, lerp(c, 1.0, 0.35), tip) * (0.75 + 0.5 * fine.r); Rough = 0.7;
		glow = Base * AmbSky.rgb * 0.22 + lerp(c, float3(0.05, 0.9, 1.0), step(0.6, frac(Rnd * 4.3)) * 0.8) * Look.y * night * (0.10 + 0.75 * tip) * (0.75 + 0.25 * sin(Tm * 0.9 + Rnd * 50.0 + C.b * 3.0));
	}
}
return max(glow, 0.0);
//! vertex
//! in C Colour
//! in Rnd InstRandom
//! in Tm Time
//! param Look vector 0,0,0,0
// the current goes through it, and comes back
if (Look.x < 1.5) return float3(0.0, 0.0, 0.0);
float k = C.b * C.b * (C.r < 0.5 ? 1.0 : 0.05);
return float3(sin(Tm * 0.55 + Rnd * 31.0 - C.b * 1.6) * 95.0 + sin(Tm * 1.30 + Rnd * 57.0 - C.b * 3.0) * 26.0, cos(Tm * 0.47 + Rnd * 23.0 - C.b * 1.3) * 80.0, -abs(sin(Tm * 0.55 + Rnd * 31.0)) * 14.0) * k;
