//! model DefaultLit
//! flags worldnormal
//! in WP WorldNoOffset
//! in V View
//! in Tm Time
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global SunDir SunCol AmbSky Weather
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Nrm float3 Normal
#include "common.hlsl"
// A lake that burns: plates of black crust that drift, break and melt again, and between them what is below
struct FLava
{
	FTip T; Texture3D N; SamplerState S;
	/** x: distance to the nearest seam between two plates, y: a number for the plate. In sizes of a plate */
	float2 Plate(float2 p, float t)
	{
		float2 n = floor(p), f = p - n, mg = 0.0, mr = 0.0;
		float best = 8.0, id = 0.0;
		for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
		{
			float2 g = float2(i, j), h = T.Hash2(n + g - 512.0 * floor((n + g) / 512.0)), r = g + 0.5 + 0.40 * sin(t * (0.6 + h.y) + 6.2831853 * h) - f;
			float d = dot(r, r);
			if (d < best) { best = d; mr = r; mg = g; id = h.x; }
		}
		best = 8.0;
		for (int l = -2; l <= 2; ++l) for (int k = -2; k <= 2; ++k)
		{
			float2 g = mg + float2(k, l), h = T.Hash2(n + g - 512.0 * floor((n + g) / 512.0)), r = g + 0.5 + 0.40 * sin(t * (0.6 + h.y) + 6.2831853 * h) - f, e = r - mr;
			if (dot(e, e) > 1e-5) best = min(best, dot(0.5 * (mr + r), normalize(e)));
		}
		return float2(best, id);
	}
	float3 Fire(float h) { return float3(1.0, 0.115, 0.010) * h * 1.7 + float3(1.0, 0.46, 0.055) * h * h * h * 3.4 + 0.6 * pow(h, 8.0); }
};
FLava L;
L.T = T; L.N = Noise3; L.S = Noise3Sampler;
float3 P = WSDemote(WP) * 0.01;
float px = max(length(ddx(P)), length(ddy(P))), near = saturate(1.25 - px * 1.6), mid = saturate(1.3 - px * 0.28);
// everything creeps, and in some places it runs
float2 p = P.xy + Tm * float2(0.55, 0.20);
float4 big = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.0021, Tm * 0.0012), 0), some = Noise3.SampleLevel(Noise3Sampler, float3(p * 0.012, Tm * 0.005), 0), fine = Noise3.SampleLevel(Noise3Sampler, float3(p * 0.085, 0.4 + Tm * 0.008), 0);
float2 w = p + (some.rb - 0.5) * 22.0 + (fine.rg - 0.5) * 2.6;
float2 a = L.Plate(w / 13.0, Tm * 0.10), b = L.Plate(w / 3.6 + 7.7, Tm * 0.16);
float river = smoothstep(0.50, 0.66, big.b * 0.60 + some.r * 0.40);                        // here nothing has had the time to grow a skin
float seam = smoothstep(0.075 + river * 0.12, 0.0, a.x) + 0.55 * smoothstep(0.070, 0.0, b.x) * smoothstep(0.30, 0.75, fine.b + river * 0.6) * mid;
float thin = smoothstep(0.62, 0.95, a.y + river * 0.35 + (fine.r - 0.5) * 0.5);
float halo = exp(-a.x * 7.0) * 0.17 + exp(-b.x * 9.0) * 0.05;
float heat = saturate(seam * 0.85 + halo + thin * 0.34 + river * (0.42 + 0.35 * fine.g) + 0.035);
heat = lerp(0.24 + 0.34 * river, heat, saturate(mid + 0.15)) * (0.88 + 0.12 * sin(Tm * 0.7 + big.r * 20.0));
// whoever is in it up to the beak sees that it has a skin everywhere, full of cracks
float close = saturate(1.1 - px * 45.0);
if (close > 0.0)
{
	float4 grit = Noise3.SampleLevel(Noise3Sampler, float3(p * 0.33, 0.7 + Tm * 0.02), 0), dust = Noise3.SampleLevel(Noise3Sampler, float3(p * 1.25, 0.2 + Tm * 0.03), 0);
	float skin = smoothstep(0.38, 0.60, grit.r * 0.55 + fine.r * 0.25 + dust.g * 0.20), crack = smoothstep(0.045, 0.0, abs(grit.b - 0.5)) * 0.35;
	heat = lerp(heat, heat * (0.92 - 0.58 * skin) + crack * (0.25 + heat * 0.5), close * 0.9);
}
Base = lerp(float3(0.030, 0.024, 0.024), float3(0.075, 0.062, 0.060), fine.r) * (1.0 - heat * 0.8);
Rough = lerp(0.52, 0.88, fine.g); Spec = 0.35;
float2 lean = (fine.rb - 0.5) * 1.2 * near + (some.rg - 0.5) * 0.5;
Nrm = normalize(float3(lean * (1.0 - heat * 0.6), 1.0));
// far away one sees more of the seams than of the plates. By day the eye is not as open as at night
return L.Fire(heat) * lerp(1.05, lerp(2.6, 1.45, close), AmbSky.a);
//! vertex
//! in WP WorldNoOffset
//! in Tm Time
float3 P = WSDemote(WP) * 0.01;
return float3(0.0, 0.0, (sin(P.x * 0.061 + Tm * 0.42) + sin(P.y * 0.083 - Tm * 0.35) + sin((P.x + P.y) * 0.031 + Tm * 0.23)) * 14.0 - 6.0);
