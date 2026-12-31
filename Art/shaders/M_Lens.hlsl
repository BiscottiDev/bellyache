//! model Unlit
//! domain PostProcess after
//! in Scene PostColour
//! in Tm Time
//! param Lens vector 0,0,0,0
//! param Tint vector 0.8,0.9,1,1
//! param Rush vector 0,0,0.5,0.5
//! param Frost texture /Game/Tip/Tex/T_frost_m mask
#include "common.hlsl"
// What sits on your own eyes. Lens: x frost, y water, z edge of the cold, w how high the picture is in pixels; Tint: the light of the sky, a: how bright the day is
struct FLens
{
	float2 Rnd(float2 p) { return frac(sin(float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)))) * 43758.5453); }
	/** Drops that run down and leave smaller ones behind. xy: which way they bend the light, z: how much water */
	float3 Run(float2 uv, float t, float k)
	{
		float2 g = float2(7.0, 1.6), p = uv * g;
		p.y -= t * 0.42;
		float col = floor(p.x);
		p.y += frac(sin(col * 91.7) * 7431.3);
		float2 id = floor(p), f = frac(p) - float2(0.5, 0.0), h = Rnd(id + 3.7);
		float ty = frac(t * (0.35 + 0.25 * h.x) + h.y), wig = sin(uv.y * 23.0 + h.x * 40.0) * 0.12 + sin(uv.y * 51.0 + h.y * 9.0) * 0.05;
		float y = 0.90 - 0.80 * (ty < 0.8 ? ty * ty * 0.4 + ty * 0.6 : 0.736 + (ty - 0.8) * 0.4);
		float2 c = float2((h.x - 0.5) * 0.55 + wig, y), d = (f - c) / g * 7.0;
		float r = 0.10 + 0.13 * h.y, m = smoothstep(r, r * 0.35, length(d)) * step(h.x * 0.9 + 0.1, k * 1.2);
		float trail = smoothstep(r * 0.65, 0.0, abs(f.x - (h.x - 0.5) * 0.55 - wig) * 1.0) * smoothstep(-0.02, 0.05, f.y - c.y) * smoothstep(0.95, 0.35, f.y - c.y + 0.1) * step(h.x * 0.9 + 0.1, k * 1.2);
		float2 bend = d * m * 2.2 + float2((f.x - (h.x - 0.5) * 0.55 - wig) * trail * 2.0, 0.0);
		return float3(bend, saturate(m + trail * 0.35));
	}
	float3 Dots(float2 uv, float t, float k, float cells)
	{
		float2 p = uv * cells, id = floor(p), h = Rnd(id * 1.7 + 11.3), f = frac(p) - 0.5 - (h - 0.5) * 0.55;
		float life = frac(h.x * 7.0 + t * 0.12), r = (0.08 + 0.26 * h.y * h.y) * smoothstep(1.0, 0.5, life), m = smoothstep(r, r * 0.3, length(f)) * step(h.y * 0.7 + 0.25, k);
		return float3(f * m * 4.0, m);
	}
};
FLens X;
float2 uv = GetViewportUV(Parameters), asp = float2(ResolvedView.ViewSizeAndInvSize.x * ResolvedView.ViewSizeAndInvSize.w, 1.0), p = uv * asp;
float2 q = uv * 2.0 - 1.0;
float3 col = Scene.rgb;
// Rush: x how much the picture is pulled out of its middle, y how much air one can see; zw: where it all comes from
if (Rush.x > 0.003)
{
	float2 from = uv - Rush.zw;
	float far = dot(from * float2(1.25, 1.0), from * float2(1.25, 1.0)), deep = SceneTextureLookup(ViewportUVToSceneTextureUV(uv, 1), 1, false).r, pull = Rush.x * smoothstep(0.035, 0.34, far) * 0.085 * saturate(1.10 - deep / 26000.0);      // the sky does not rush past anybody
	float j = frac(52.9829189 * frac(dot(uv * ResolvedView.ViewSizeAndInvSize.xy, float2(0.06711056, 0.00583715))));
	float3 sum = 0.0;
	for (int i = 0; i < 7; ++i) sum += SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(uv - from * pull * ((i + j) / 7.0), 0.001, 0.999), 14), 14, false).rgb;
	col = lerp(col, sum / 7.0, saturate(pull * 60.0));
}
if (Rush.y > 0.003)
{
	float2 from = (uv - Rush.zw) * asp;
	float a = atan2(from.y, from.x) * 34.0, r = length(from), id = floor(a), h = frac(sin(id * 91.17) * 47453.5453), t = Tm * (2.6 + 2.2 * h) + h * 17.0;
	float beat = frac(t), dash = smoothstep(0.0, 0.10, beat - (1.15 - r) * 0.55) * smoothstep(0.42, 0.12, beat - (1.15 - r) * 0.55), thin = smoothstep(0.5, 0.0, abs(frac(a) - 0.5) * (2.6 + 5.0 * h));
	col += thin * dash * smoothstep(0.34, 0.80, r) * step(0.55, frac(h * 7.7 + floor(t) * 0.37)) * Rush.y * 0.20;
}
float water = Lens.y, cold = Lens.x;
if (water > 0.004)
{
	// the film of water pulls back from the middle first, then it is only drops
	float film = smoothstep(0.55, 1.0, water), t = Tm;
	float3 a = X.Run(p, t, water), b = X.Run(p * 1.63 + 5.1, t * 1.2 + 4.0, water * 0.9), c = X.Dots(p + 0.37, t, water * 1.1, 13.0), e = X.Dots(p * 1.3 + 7.7, t, water, 27.0);
	float2 sheet = float2(sin(p.y * 9.0 + t * 5.0 + sin(p.x * 7.0 + t * 3.0) * 1.6), cos(p.x * 8.0 - t * 4.0 + sin(p.y * 6.0) * 1.7)) * film;
	float2 off = -(a.xy + b.xy * 0.7) * 0.050 - (c.xy + e.xy * 0.6) * 0.022 + sheet * 0.016;
	float wet = saturate(a.z + b.z + c.z + e.z);
	float2 at = clamp(uv + off / asp, 0.002, 0.998);
	float3 bent = SceneTextureLookup(ViewportUVToSceneTextureUV(at, 14), 14, true).rgb;
	float hl = saturate((a.y + b.y + c.y + e.y) * 1.6 - 0.35);
	col = lerp(col, bent, saturate(wet * 1.6 + film)) + hl * hl * wet * Tint.rgb * 0.22 * Tint.a;
}
if (cold > 0.004)
{
	// ice flowers from the rim, as in the glass of the windows
	float2 fu = float2((uv.x - 0.5) * 0.94 + 0.5, (uv.y - 0.5) * 0.94 + 0.5);
	float3 f = Texture2DSampleLevel(Frost, FrostSampler, fu, 0).rgb, f2 = Texture2DSampleLevel(Frost, FrostSampler, float2(1.0 - fu.y, fu.x), 0).rgb;
	float age = lerp(f.r, f2.r, 0.35) + 0.10 * dot(q, q) * -0.5 + 0.05, grown = smoothstep(0.0, 0.16, cold * 0.86 - age), rim = smoothstep(0.10, 0.0, abs(cold * 0.86 - age)) * step(age, cold * 0.86);
	float line_ = max(f.g, f2.g * 0.8), thick = grown * saturate(0.30 + line_ * 0.8 + f.b * 0.25);
	// how the ice bends the light: a soft slope with a limit, or neighbouring pixels would look at quite different places
	const float e = 0.0016;
	float2 slope = float2(Texture2DSampleLevel(Frost, FrostSampler, fu + float2(e, 0.0), 1).g - Texture2DSampleLevel(Frost, FrostSampler, fu - float2(e, 0.0), 1).g,
		Texture2DSampleLevel(Frost, FrostSampler, fu + float2(0.0, e), 1).g - Texture2DSampleLevel(Frost, FrostSampler, fu - float2(0.0, e), 1).g);
	float2 at = clamp(uv - clamp(slope * 0.012, -0.005, 0.005) * grown + (f.b - 0.5) * 0.010 * grown, 0.002, 0.998);
	float3 behind = SceneTextureLookup(ViewportUVToSceneTextureUV(at, 14), 14, true).rgb;
	float3 ice = Tint.rgb * (0.50 + 0.38 * line_ + 0.12 * f.b) * lerp(0.30, 0.95, Tint.a);
	col = lerp(lerp(col, behind, grown), ice, thick * 0.62) + rim * line_ * Tint.rgb * 0.18 * Tint.a;
}
return col;
