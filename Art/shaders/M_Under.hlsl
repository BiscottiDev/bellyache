//! model Unlit
//! domain PostProcess
//! in Scene PostColour
//! in Gn PostNormal
//! in WP World
//! in Cam Camera
//! in Tm Time
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Rip texture /Engine/EngineResources/Black.Black mask
//! param W0 vector 0.92,0.39,0.3696,0.105
//! param W1 vector -0.45,0.89,0.5712,0.075
//! param W2 vector 0.62,-0.78,0.9973,0.045
//! param W3 vector -0.96,-0.28,1.8480,0.022
//! param Phase vector 0,0,0,0
//! param Clear scalar 0
//! global SunDir SunCol AmbSky Heart Weather
#include "common.hlsl"
// The water in front of your eyes, decided for each pixel: the surface may run right across the picture
struct FUnder
{
	float Wave(float2 p, float4 a, float4 b, float4 c, float4 d, float4 ph)
	{
		return a.w * sin(dot(p, a.xy) * a.z + ph.x) + b.w * sin(dot(p, b.xy) * b.z + ph.y) + c.w * sin(dot(p, c.xy) * c.z + ph.z) + d.w * sin(dot(p, d.xy) * d.z + ph.w);
	}
	// the rings around everything that splashes, as the surface itself has them (M_Sea)
	// (blended by hand: the card does it in steps of 1/256 of a cell, and right before the eye that is a staircase)
	float Ring(Texture2D R, float2 p)
	{
		float2 u = p / 108.0 + 0.5, t = u * 384.0 - 0.5, i = floor(t), f = t - i;
		if (any(abs(u - 0.5) > 0.495)) return 0.0;
		float a = R.Load(int3(i, 0)).r, b = R.Load(int3(i + float2(1.0, 0.0), 0)).r, c = R.Load(int3(i + float2(0.0, 1.0), 0)).r, e = R.Load(int3(i + 1.0, 0)).r;
		return clamp((lerp(lerp(a, b, f.x), lerp(c, e, f.x), f.y) - 0.5) * 4.0, -0.5, 0.5) * 0.55;
	}
	// light bundled by the waves, as a net of bright lines
	float Web(Texture3D V, SamplerState S, float2 p, float t)
	{
		float a = V.SampleLevel(S, float3(p * 0.090 + float2(t * 0.013, -t * 0.009), t * 0.041), 0).g, b = V.SampleLevel(S, float3(p.yx * 0.071 - float2(t * 0.011, t * 0.006), t * 0.033 + 0.4), 0).g;
		return smoothstep(0.34, 0.05, a * b * 1.6 + min(a, b) * 0.22);
	}
};
FUnder F;
float3 C = WSDemote(Cam) * 0.01, P = WSDemote(WP) * 0.01, ray = P - C;
float far = length(ray);
float3 d = ray / max(far, 1e-4);
float3 Q = C + d * (ResolvedView.NearPlane * 0.01 / max(dot(d, ResolvedView.ViewForward), 0.2));       // on the glass itself, where the surface is cut open
float over = Q.z - F.Wave(Q.xy, W0, W1, W2, W3, Phase) - F.Ring(Rip, Q.xy), one = max(fwidth(over), 2e-5), under = smoothstep(one, -one, over);
if (over > one * 12.0) return Scene.rgb;
// Clear: water as it is far from every coast. One sees four times as far in it, and there is a race down there
float way = min(far, lerp(160.0, 430.0, Clear)), at = max(F.Wave(C.xy, W0, W1, W2, W3, Phase) + F.Ring(Rip, C.xy) - C.z, 0.0);
const float3 kv = lerp(float3(0.105, 0.042, 0.034), float3(0.0215, 0.0092, 0.0078), Clear), kd = lerp(float3(0.052, 0.027, 0.019), float3(0.0100, 0.0046, 0.0032), Clear);      // lost per metre of sight, per metre of depth
float3 s = SunDir.xyz, sr = normalize(float3(s.xy * 0.75, sqrt(max(1.0 - dot(s.xy, s.xy) * 0.5625, 0.05))));
// beams: walk along the ray and look where its points sit under the net of light
float dither = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8), beam = 0.0, sum = 0.0;
float reach = min(way, lerp(34.0, 120.0, Clear));
const int N = Weather.y > 0.75 ? 4 : Weather.y > 0.25 ? 6 : 9;
for (int i = 0; i < N; ++i)
{
	float t = (i + dither) / N;
	t = t * t * reach;
	float3 X = C + d * t;
	float below = max(-X.z, 0.0), w = exp(-t * lerp(0.05, 0.014, Clear)) * (0.15 + t);
	beam += F.Web(Noise3, Noise3Sampler, (X.xy + sr.xy / sr.z * below) * lerp(0.42, 0.115, Clear), Tm * lerp(1.0, 0.45, Clear)) * w * exp(-below * lerp(0.055, 0.005, Clear));
	sum += w;
}
beam = beam / max(sum, 1e-3);
float toSun = saturate(dot(d, sr));
float3 a = max(kv - kd * d.z, lerp(0.012, 0.0035, Clear)), path = exp(-kd * at) * (1.0 - exp(-a * way)) / a;
float3 light = AmbSky.rgb * (0.80 + 0.45 * d.z) + SunCol.rgb * (0.10 + 0.95 * beam) * (0.32 + 1.5 * pow(toSun, 7.0));
float3 veil = lerp(float3(0.0042, 0.0245, 0.0300), float3(0.00075, 0.0058, 0.0080), Clear) * light * path;
// what is seen through it
float deep = max(F.Wave(P.xy, W0, W1, W2, W3, Phase) - P.z, 0.0);
float web = F.Web(Noise3, Noise3Sampler, (P.xy + sr.xy / sr.z * deep) * lerp(1.0, 0.36, Clear), Tm * lerp(1.0, 0.7, Clear));
float lit = saturate(deep * 8.0) * exp(-deep * lerp(0.10, 0.006, Clear)) * lerp(step(far, 150.0), smoothstep(260.0, 90.0, far) * 0.85, Clear);
lit *= dot(Gn.xyz, Gn.xyz) > 0.25 ? saturate(Gn.z * 0.72 + 0.48) : 1.0;            // the net falls from above: nothing on the bottom of a ship, a little on its sides
float3 col = Scene.rgb * (1.0 + (web * 1.9 - 0.45) * lit * saturate(SunCol.g * 1.2)) * exp(-kv * way - kd * deep * 0.55) + veil;
// where the surface crosses the glass it climbs up a little: dark below, a line of light on top
float px = over / one;
col *= 1.0 - 0.45 * exp(px * 0.10) * step(px, 0.0);
col = lerp(Scene.rgb, col, under);
return col + (AmbSky.rgb * 0.55 + SunCol.rgb * 0.10) * exp(-(px - 2.0) * (px - 2.0) * 0.10) * 0.8;
