//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! in Tm Time
//! param Look vector 1,0,0,0
//! param Tilt vector 0,0,0,0
//! param Hue vector 0.56,0.83,1.0,0
//! param Noise texture /Game/Tip/Tex/T_noise3 volume
//! out Op float Opacity
#include "common.hlsl"
// A playing card made of ice. Look: x side (0 back, 1 handy, 2 fancy, 3 ridiculous), y how much the mouse is on it, z white flash, w how far it has dissolved.
// Tilt: xy which way it leans, z a number of its own. The card is 300 by 440 units
struct FCard
{
	float Rr(float2 p, float2 h, float r) { float2 q = abs(p) - h + r; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
	/** One arm of a snowflake, mirrored six times */
	float Flake(float2 p, float s)
	{
		float a = atan2(p.y, p.x), l = length(p) / s, k = 1.0471976;
		a = abs(frac(a / k + 0.5) - 0.5) * k;
		float2 q = float2(cos(a), sin(a)) * l;
		float d = abs(q.y) + max(q.x - 1.0, 0.0) * 4.0;
		for (int i = 0; i < 3; ++i) { float at = 0.34 + 0.22 * i, len = 0.30 - 0.07 * i; float2 b = q - float2(at, 0.0); float2 dir = float2(0.5, 0.866); float t = clamp(dot(b, dir), 0.0, len); d = min(d, length(b - dir * t)); }
		return d * s;
	}
	float3 Rainbow(float t) { return 0.62 + 0.38 * cos(6.2831 * (t + float3(0.0, 0.33, 0.67))); }
};
FCard K;
float2 p = (U - 0.5) * float2(300.0, 440.0);
float w = max(fwidth(p.x), 0.4);
float edge = K.Rr(p, float2(150.0, 220.0), 22.0);
float side = Look.x, hover = Look.y;
float2 lean = Tilt.xy;
float grain = T.Fbm(float3(p * 0.021 + 40.0, 3.1 + Tilt.z * 9.0)), fine = T.Fbm(float3(p * 0.085 + 70.0, 7.7 + Tilt.z * 5.0));
// light that slides over the card as it leans, and by itself now and then
float along = dot(p / 440.0, normalize(float2(0.80, 0.55)));
float sweep = frac(Tm * 0.11 + Tilt.z * 0.37) * 3.2 - 1.6;
float glare = exp(-pow((along - lean.x * 0.55 - lean.y * 0.35) * 5.5, 2.0)) * (0.10 + 0.40 * hover) + exp(-pow((along - sweep) * 9.0, 2.0)) * 0.22;
float3 hue = Hue.rgb, c;
if (side < 0.5)
{
	// the back: a snowflake pressed into dark ice
	float3 deep = float3(0.035, 0.105, 0.165), pale = float3(0.42, 0.72, 0.90);
	c = lerp(deep * 1.5, deep * 0.75, U.y) + 0.05 * (grain - 0.5);
	float big = K.Flake(p, 104.0), small = 1e3;
	float2 cell = float2(50.0, 55.0), q = p + float2(fmod(floor((p.y + 550.0) / cell.y), 2.0) * 25.0, 0.0);
	q = (frac((q + 500.0) / cell) - 0.5) * cell;
	small = K.Flake(q, 13.0);
	float ring = abs(length(p) - 122.0);
	c = lerp(c, pale * 0.34, smoothstep(1.6 + w, 0.8, small) * smoothstep(122.0, 136.0, length(p)) * 0.55);
	c = lerp(c, pale, smoothstep(3.0 + w, 1.6, big) * 0.90);
	c += pale * 0.22 * exp(-big * 0.085);
	c = lerp(c, pale * 0.8, smoothstep(1.8 + w, 0.9, ring) * 0.8 + smoothstep(1.2 + w, 0.5, abs(ring - 7.0)) * 0.5);
	c = lerp(c, pale * 0.75, smoothstep(1.4 + w, 0.7, abs(edge + 13.0)) * 0.8);
}
else
{
	// the picture: rays behind whoever is in it, then darker ice for the words
	float2 m = p - float2(0.0, -72.0) + lean * float2(-10.0, -8.0);
	float a = atan2(m.y, m.x), l = length(m);
	float rays = smoothstep(0.30, 0.75, 0.5 + 0.5 * sin(a * 9.0 + Tm * 0.22 + Tilt.z * 5.0)) * 0.6 + smoothstep(0.35, 0.8, 0.5 + 0.5 * sin(a * 14.0 - Tm * 0.17)) * 0.4;
	float3 top = lerp(hue * 0.42, hue * 0.12, saturate(l / 230.0)) + hue * rays * 0.26 * exp(-l / 150.0) * smoothstep(12.0, 70.0, l);
	top += hue * 0.55 * exp(-l * l / 9000.0) * (0.55 + 0.45 * hover);
	top += 0.10 * (grain - 0.5) * hue;
	if (side > 1.5 && side < 2.5)
	{
		// fancy: northern lights
		float n = Noise.SampleLevel(NoiseSampler, float3(p.x * 0.0045 + Tm * 0.02, p.y * 0.0012, Tm * 0.03 + Tilt.z), 0).b;
		float band = exp(-pow((p.y + 150.0 - (n - 0.5) * 190.0) / 46.0, 2.0));
		top += lerp(float3(0.30, 0.95, 0.80), hue, 0.45 + 0.35 * sin(p.x * 0.02)) * band * (0.34 + 0.4 * n);
	}
	if (side > 2.5)
	{
		// ridiculous: foil that breaks the light
		float3 foil = K.Rainbow(along * 1.9 + lean.x * 0.5 - lean.y * 0.3 + grain * 0.35 + Tm * 0.02);
		top = lerp(top, top * 0.55 + foil * float3(0.62, 0.48, 0.28), 0.42 * saturate(1.15 - l / 260.0));
	}
	float words = smoothstep(26.0, 46.0, p.y);
	float3 dark = lerp(float3(0.040, 0.105, 0.160), float3(0.020, 0.055, 0.090), saturate((p.y - 30.0) / 190.0)) + hue * 0.055 + 0.02 * (fine - 0.5);
	c = lerp(top, dark, words);
	c = lerp(c, hue, exp(-pow((p.y - 36.0) / 1.3, 2.0)) * smoothstep(132.0, 60.0, abs(p.x)) * 0.8);
	// the frame: brushed metal in the colour of the card
	float rim = smoothstep(-9.0 - w, -9.0, edge);
	float brush = 0.5 + 0.5 * sin((p.x * 0.7 + p.y) * 0.030 + lean.x * 5.0 + lean.y * 4.0 + grain * 2.0);
	float3 metal = lerp(hue * 0.38, lerp(hue, 1.0, 0.45), brush * brush);
	if (side > 2.5) metal = lerp(metal, K.Rainbow(along * 1.3 + brush * 0.4 + lean.x * 0.6 + Tm * 0.05) * float3(1.0, 0.82, 0.5) * 1.1, 0.40);
	c = lerp(c, metal, rim);
	c = lerp(c, float3(0.01, 0.03, 0.05), smoothstep(1.6 + w, 0.6, abs(edge + 10.5)) * 0.65);
	// sparks of frost in the corners
	float corner = saturate(1.0 - length(max(abs(p) - float2(92.0, 160.0), 0.0) - float2(48.0, 50.0)) / 70.0);
	c += lerp(hue, 1.0, 0.5) * corner * smoothstep(0.52, 0.72, fine) * 0.30 * (1.0 - rim);
	if (side > 2.5)
	{
		float2 g = p / 26.0, id = floor(g), f = frac(g) - 0.5;
		float r = T.Hash1(float3(id, 3.0 + floor(Tilt.z * 10.0)));
		float tw = pow(saturate(sin(Tm * (1.5 + r * 2.5) + r * 40.0 + (lean.x + lean.y) * 5.0)), 12.0) * step(0.62, r);
		f -= (float2(frac(r * 7.0), frac(r * 13.0)) - 0.5) * 0.5;
		float s = max(0.0, 1.0 - abs(f.x) * 14.0) * max(0.0, 1.0 - abs(f.y) * 2.4) + max(0.0, 1.0 - abs(f.y) * 14.0) * max(0.0, 1.0 - abs(f.x) * 2.4);
		c += float3(1.0, 0.92, 0.7) * s * tw * 0.9;
	}
}
c += glare * lerp(hue, 1.0, 0.6) * (side < 0.5 ? 0.45 : 0.85);
c = lerp(c, 1.0, saturate(Look.z));
float a0 = saturate(0.5 - edge / w);
if (Look.w > 0.0)
{
	// it turns to light from the lower edge up
	float n = grain * 0.55 + fine * 0.25 + (1.0 - U.y) * 0.45, k = Look.w * 1.45 - 0.1;
	float burn = smoothstep(k, k + 0.09, n);
	c = lerp(lerp(hue, 1.0, 0.7), c, smoothstep(k + 0.05, k + 0.20, n));
	a0 *= burn;
}
Op = a0 * ColA;
return T.Srgb(saturate(c));
