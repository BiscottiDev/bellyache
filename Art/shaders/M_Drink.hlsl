//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! in Tm Time
//! param Size vector 100,120,0,0
//! param Look vector 1,0.8,0,0
//! param C0 vector 0.55,0.80,0.95,0.5
//! param C1 vector 0.10,0.35,0.85,0.5
//! param C2 vector 0.10,0.70,0.40,0
//! param C3 vector 0.45,0.20,0.80,0
//! param C4 vector 0.90,0.30,0.35,0
//! param C5 vector 0.05,0.08,0.30,0
//! param Noise texture /Game/Tip/Tex/T_noise3 volume
//! out Op float Opacity
#include "common.hlsl"
#include "liquid2d.hlsl"
// A cocktail from the side. Look: x known (0: only its shape), y how full, z which glass (0 tumbler 1 highball 2 coupe 3 hurricane 4 martini), w how it sways
struct FGlassy
{
	/** Half width of the bowl at a height; yb and yt: where it begins and ends */
	float Wide(float y, int kind, out float yb, out float yt)
	{
		if (kind == 0) { yb = -0.66; yt = 0.52; return 0.50 + 0.07 * y; }
		if (kind == 1) { yb = -0.80; yt = 0.74; return 0.335 + 0.02 * y; }
		if (kind == 2) { yb = -0.02; yt = 0.58; return 0.68 * sqrt(saturate(1.0 - pow(saturate((0.58 - y) / 0.62), 2.3))); }
		if (kind == 3) { yb = -0.52; yt = 0.80; float t = saturate((y + 0.52) / 1.32); return 0.16 + 0.27 * sin(min(t * 2.9, 1.9)) - 0.10 * smoothstep(0.55, 0.85, t) + 0.10 * smoothstep(0.80, 1.0, t); }
		yb = -0.04; yt = 0.60; return 0.05 + 0.66 * saturate((y + 0.04) / 0.64);
	}
};
FGlassy Gl;
float asp = Size.x / Size.y;
float2 p = float2((U.x - 0.5) * 2.0 * asp, (0.5 - U.y) * 2.0);
float px = max(length(ddx(p)), 1e-5);
int kind = (int)(Look.z + 0.5);
float yb, yt, w = Gl.Wide(clamp(p.y, -0.9, 0.9), kind, yb, yt), y2, y3;
float w2 = Gl.Wide(clamp(p.y + 0.01, -0.9, 0.9), kind, y2, y3), slope = (w2 - w) / 0.01, side = (abs(p.x) - w) / sqrt(1.0 + slope * slope);
float bowl = max(side, max(p.y - yt, yb - p.y)), wall = kind == 1 ? 0.045 : 0.040, thick = kind == 0 ? 0.13 : kind == 1 ? 0.10 : 0.045;
bool stem = kind >= 2;
float foot = 1.0;
if (stem)
{
	float low = -0.86;
	foot = min(max(abs(p.x) - 0.028 - 0.05 * smoothstep(low + 0.22, low, p.y) - 0.03 * smoothstep(yb - 0.14, yb, p.y), max(p.y - yb - 0.01, low - p.y)), (length(p / float2(0.40, 0.055) - float2(0.0, low / 0.055)) - 1.0) * 0.055);
}
float all_ = min(bowl, foot), body = saturate(0.5 - all_ / px);
float inner = saturate(0.5 - max(side + wall, max(p.y - yt, yb + thick - p.y)) / px);
float2 v = float2(p.x / max(w, 0.05), (p.y - yb) / (yt - yb));
if (Look.x < 0.5)
{
	// not mixed yet: a glass in the dark
	float rim = saturate(0.5 + (all_ + 0.022) / px) * body;
	Op = (0.30 * body + 0.40 * rim) * ColA;
	return T.Srgb(lerp(float3(0.10, 0.20, 0.29), float3(0.45, 0.62, 0.74), rim));
}
float4 O = float4(0.62, 0.84, 0.96, 0.10 * body);
float bottom = yb + thick, level = lerp(bottom, yt, 0.90 * Look.y) + Look.w * p.x * 0.35 + 0.006 * sin(p.x * 14.0 + Tm * 2.0);
float liq = inner * saturate(0.5 + (level - p.y) / px);
if (liq > 0.0)
{
	float t = saturate((p.y - bottom) / max(level - bottom, 0.02));
	float n = Texture3DSampleLevel(Noise, NoiseSampler, float3(p.x * 0.45 + 0.2, p.y * 0.25 - Tm * 0.012, Tm * 0.02 + kind * 0.13), 0).r;
	float3 c = Mx.At(saturate(t + (n - 0.5) * 0.13), 0.055, C0, C1, C2, C3, C4, C5);
	c *= 0.70 + 0.42 * sqrt(saturate(1.0 - v.x * v.x)) + 0.12 * t;
	c += c * 0.55 * smoothstep(0.35, 0.85, v.x) * smoothstep(1.0, 0.88, v.x);
	// two cubes of old ice
	for (int i = 0; i < 2; ++i)
	{
		float s = min(w, 0.4) * (i ? 0.36 : 0.42), a = (i ? 0.5 : -0.35) + 0.06 * sin(Tm * 0.9 + i * 2.0);
		float2 q = p - float2(i ? 0.13 : -0.12, level - s * (i ? 1.05 : 0.62)) * float2(min(w, 0.42) / 0.42, 1.0);
		q = float2(q.x * cos(a) - q.y * sin(a), q.x * sin(a) + q.y * cos(a));
		float e = Mx.Box(q, s * 0.86, s * 0.22);
		c = lerp(c, c * 0.72 + 0.34, saturate(0.5 - e / px) * (0.45 + 0.40 * smoothstep(-s * 0.35, 0.0, e) + 0.25 * saturate(q.y / s)));
	}
	c += Mx.Fizz(float2(p.x, -p.y), Tm * 0.6, 0.17, 0.35) * 0.30;
	c = lerp(c, 1.0, 0.60 * smoothstep(0.020, 0.0, abs(p.y - level + 0.008)));
	O = Mx.Over(float4(saturate(c), liq * 0.97), O);
}
float rim = saturate(0.5 + (all_ + 0.016) / px) * body, mouth = smoothstep(0.022, 0.0, abs(p.y - yt + 0.012)) * step(abs(p.x), w) * body;
O = Mx.Over(float4(0.86, 0.96, 1.0, saturate(rim * 0.62 + mouth * 0.35 + 0.16 * smoothstep(-wall * 1.6, 0.0, side) * body)), O);
float gl = smoothstep(0.075, 0.03, abs(v.x + 0.66)) * smoothstep(0.02, 0.10, v.y) * smoothstep(0.98, 0.80, v.y) + 0.45 * smoothstep(0.035, 0.01, abs(v.x + 0.50)) * smoothstep(0.25, 0.40, v.y) * smoothstep(0.95, 0.70, v.y);
O = Mx.Over(float4(1.0, 1.0, 1.0, saturate(gl) * 0.55 * saturate(0.5 - bowl / px)), O);
Op = saturate(O.a) * ColA;
return T.Srgb(O.rgb);
