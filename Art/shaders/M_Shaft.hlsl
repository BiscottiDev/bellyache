//! model Unlit
//! blend Additive
//! flags twosided nodepth nofog
//! in WP World
//! in Cam Camera
//! in Side Side
//! in SD SceneDepth
//! in Tm Time
//! param Top vector 0,0,0,10
//! param Way vector 0,0,1,60
//! param Tint vector 1,1,1,0.03
//! param Dim scalar 0
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
#include "common.hlsl"
// A beam of light that falls through an opening. The mesh only says which pixels may see it; how much of it lies on the way is worked out here.
// Top: the middle of the opening, metres, a: how wide it is. Way: towards the light, a: how long it is. Tint: a: how thick the air is
// Dim: how much of it is lost on the way to the eye, per metre (water)
if (Side > 0.0) return 0.0;
float3 C = WSDemote(Cam) * 0.01, P = WSDemote(WP) * 0.01, d = normalize(P - C), a = Way.xyz, o = C - Top.xyz;
float far = SD * 0.01 / max(dot(d, ResolvedView.ViewForward), 0.05);
float3 q = o - a * dot(o, a), e = d - a * dot(d, a);
float A = max(dot(e, e), 1e-5), B = dot(q, e), D = B * B - A * (dot(q, q) - Top.w * Top.w);
if (D <= 0.0) return 0.0;
float s = sqrt(D), t0 = max((-B - s) / A, 0.0), t1 = min((-B + s) / A, far), da = dot(d, a), oa = dot(o, a);
if (abs(da) > 1e-4) { float u0 = -oa / da, u1 = (-Way.w - oa) / da; t0 = max(t0, min(u0, u1)); t1 = min(t1, max(u0, u1)); }
if (t1 <= t0) return 0.0;
float through = t1 - t0, sum = 0.0, dither = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8);
const int N = 7;
for (int i = 0; i < N; ++i)
{
	float3 X = C + d * (t0 + through * (i + dither) / N), r = X - Top.xyz;
	float h = dot(r, a);
	float3 w = r - a * h;
	// strings of light in it, and dust that crosses them
	float rays = Noise3.SampleLevel(Noise3Sampler, float3(w.xy * 0.034, 0.2 + Tm * 0.004), 0).r * 0.6 + Noise3.SampleLevel(Noise3Sampler, float3(w.xy * 0.105, 0.7 - Tm * 0.006), 0).r * 0.4;
	float dust = Noise3.SampleLevel(Noise3Sampler, X * 0.040 + Tm * float3(0.010, 0.006, -0.014), 0).g;
	sum += smoothstep(0.0, 0.55, 1.0 - dot(w, w) / (Top.w * Top.w)) * (0.20 + 1.6 * smoothstep(0.36, 0.64, rays)) * (0.45 + 1.0 * dust) * saturate(1.0 + 0.6 * h / Way.w);
}
return Tint.rgb * (1.0 - exp(-through * sum / N * Tint.a)) * (0.70 + 1.5 * pow(saturate(da), 5.0)) * exp(-(t0 + 0.4 * through) * Dim);
