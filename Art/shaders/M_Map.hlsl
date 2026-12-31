//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! in Tm Time
//! param Size vector 150,262,0,0
//! param Sea vector 0.3,1,0,0
//! param Tops0 vector 0,0.05,0.15,0.3
//! param Tops1 vector 0.5,0.75,1,1
//! param C0 vector 0.90,0.95,1.0,1
//! param C1 vector 0.10,0.35,0.85,1
//! param C2 vector 0.10,0.70,0.40,1
//! param C3 vector 0.45,0.20,0.80,1
//! param C4 vector 0.90,0.30,0.35,1
//! param C5 vector 0.05,0.08,0.30,1
//! param Map texture /Engine/EngineResources/Black.Black mask
//! out Op float Opacity
#include "common.hlsl"
#include "liquid2d.hlsl"
// The whole iceberg from the side, as it stands this moment. Map: r how near its face is, g how thick it is, b melted lately.
// Sea: x where the water stands (0 top, 1 bottom), y how much of the deep is shown, z glow of the next rise, w the thing below
struct FMap
{
	float Cov(Texture2D M, SamplerState S, float2 u) { return smoothstep(0.004, 0.045, M.SampleLevel(S, u, 0).g) * step(0.0, u.x) * step(u.x, 1.0) * step(0.0, u.y) * step(u.y, 1.0); }
	float Face(Texture2D M, SamplerState S, float2 u, float else_) { float4 t = M.SampleLevel(S, u, 0); return t.g > 0.02 ? t.r / max(smoothstep(0.0, 0.03, t.g), 0.3) : else_; }
};
FMap F;
float2 px = float2(ddx(U.x), ddy(U.y)), e = float2(1.0 / 128.0, 1.0 / 224.0);
float4 m = Map.SampleLevel(MapSampler, U, 0);
float cov = F.Cov(Map, MapSampler, U), around = 0.0;
for (int i = 0; i < 12; ++i) { float a = i * 0.5236; around = max(around, F.Cov(Map, MapSampler, U + float2(cos(a), sin(a)) * e * 2.6)); }
float line_ = Sea.x + (sin(U.x * 34.0 + Tm * 1.7) + 0.6 * sin(U.x * 61.0 - Tm * 2.3)) * 0.0022, under = smoothstep(-0.6, 0.6, (U.y - line_) / max(abs(px.y), 1e-5));
float side = smoothstep(0.0, 0.16, U.x) * smoothstep(1.0, 0.84, U.x), deep = saturate((U.y - line_) / max(1.0 - line_, 0.05));
// the sea around it
float4 O = float4(0.055, 0.235, 0.36, under * side * 0.50 * (1.0 - deep * 0.72) * Sea.y);
O = Mx.Over(float4(0.02, 0.07, 0.11, around * 0.62 * (1.0 - under * 0.35)), O);
if (cov > 0.0)
{
	float d = m.r, w = 1.6;
	float dx = F.Face(Map, MapSampler, U + float2(e.x * w, 0), d) - F.Face(Map, MapSampler, U - float2(e.x * w, 0), d), dy = F.Face(Map, MapSampler, U + float2(0, e.y * w), d) - F.Face(Map, MapSampler, U - float2(0, e.y * w), d);
	float3 n = normalize(float3(-dx * 7.0, dy * 7.0, 1.0));
	float l = saturate(dot(n, normalize(float3(-0.55, 0.62, 0.56))));
	float v = U.y + (T.Noise(float3(U * float2(14.0, 9.0), 1.0)) - 0.5) * 0.012, s = 0.0025;
	float3 c = C0.rgb;
	c = lerp(c, C1.rgb, smoothstep(-s, s, v - Tops0.y));
	c = lerp(c, C2.rgb, smoothstep(-s, s, v - Tops0.z));
	c = lerp(c, C3.rgb, smoothstep(-s, s, v - Tops0.w));
	c = lerp(c, C4.rgb, smoothstep(-s, s, v - Tops1.x));
	c = lerp(c, C5.rgb, smoothstep(-s, s, v - Tops1.y));
	c = Mx.See(c);
	float3 up = c * (0.42 + 0.72 * l) + 0.22 * pow(l, 6.0) + 0.10 * (1.0 - smoothstep(0.0, 0.5, m.g));
	float3 low = lerp(up, float3(0.06, 0.22, 0.34), 0.55 + 0.35 * deep) * (0.95 - 0.45 * deep);
	c = lerp(up, low, under);
	c += float3(0.9, 0.55, 0.2) * m.b * 0.8;
	// something is asleep down there
	float2 q = (U - float2(0.5, 1.0 - 0.19)) * float2(1.0, 1.75);
	c += float3(0.45, 0.62, 1.0) * Sea.w * exp(-dot(q, q) * 26.0) * under;
	O = Mx.Over(float4(saturate(c), cov * lerp(1.0, 0.86 - 0.34 * deep, under)), O);
}
float wl = smoothstep(1.5, 0.3, abs(U.y - line_) * Size.y) * side;
O = Mx.Over(float4(lerp(float3(0.72, 0.93, 1.0), float3(1.0, 0.82, 0.45), Sea.z), wl * 0.95), O);
Op = saturate(O.a) * ColA;
return T.Srgb(O.rgb);
