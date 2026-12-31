//! model DefaultLit
//! blend Masked
//! flags worldnormal
//! in N VertexNormal
//! in V View
//! in C Colour
//! in U UV 0
//! in W UV 1
//! in A UV 2
//! in WP World
//! in Tm Time
//! param Top vector 0.62,0.86,1.0,1
//! param Deep vector 0.10,0.42,0.75,1
//! param Accent vector 1.0,0.42,0.10,1
//! param Live vector 1,0,0,0
//! global SunDir SunCol AmbSky AmbGround
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
//! out Cut float Mask
#include "common.hlsl"
// Everything the penguin slides on. U, W.x: place in the thing itself (metres). A: metres along the slide, -1..1 across it.
// C: kind / 16, 1 on the surface and 0 at the keel, 1 near an edge. Live: how much is there, how broken, how bright, seed
struct FBelly
{
	FTip T;
	/** Distance to the nearest crack: borders between cells */
	float Crack(float2 x)
	{
		float2 i = floor(x), f = frac(x);
		float a = 9.0, b = 9.0;
		for (int y = -1; y <= 1; ++y) for (int k = -1; k <= 1; ++k)
		{
			float2 g = float2(k, y), r = g + T.Hash2(i + g) - f;
			float d = dot(r, r);
			if (d < a) { b = a; a = d; } else if (d < b) b = d;
		}
		return sqrt(b) - sqrt(a);
	}
};
FBelly B;
float3 P = WSDemote(WP), n = normalize(N), v = normalize(V);
int kind = (int)floor(C.r * 16.0 + 0.5);
float depth = 1.0 - C.g, edge = C.b;
float3 q = float3(U, W.x);
bool flat_ = abs(n.z) > 0.5;
float2 s = flat_ ? q.xy : abs(n.x) > abs(n.y) ? q.yz : q.xz;
float2 look = flat_ ? v.xy / max(abs(v.z), 0.25) : float2(0, 0);
float px = max(length(ddx(P)), length(ddy(P)));                    // cm of a pixel
float near = saturate(1.6 - px * 0.35);
float big = T.Fbm(q * 0.55 + Live.w), fine = T.Noise(q * 7.0);
float f = pow(1.0 - saturate(dot(n, v)), 4.0);
float wrap = saturate(dot(n, SunDir.xyz) * 0.5 + 0.5);
float through = pow(saturate(dot(-v, normalize(SunDir.xyz + n * 0.3))), 3.0);
float3 glow = 0;
Spec = 0.5; Occ = 1.0; Nrm = n;

float3 ice = lerp(Top.rgb, Deep.rgb, saturate(depth * 1.15 + (big - 0.5) * 0.55));
Base = ice; Rough = 0.16;

if (kind == 0 || kind == 3 || kind == 4 || kind == 5)
{
	// ---- ice: cracks at two depths, frost on top of it
	float broken = Live.y;
	float scale = kind == 3 ? 1.5 : 0.62;
	float c1 = B.Crack(s * scale - look * 0.10 * scale + (big - 0.5) * 0.5), c2 = B.Crack(s * scale * 0.55 - look * 0.42 * scale + 7.3);
	float line1 = smoothstep(0.050 + broken * 0.07, 0.0, c1), line2 = smoothstep(0.10, 0.0, c2);
	float has = kind == 5 ? 0.0 : 1.0;
	Base = lerp(Base, lerp(Top.rgb, 1.0, 0.72), (line1 * (0.75 + 0.25 * broken) + line2 * 0.34) * has * lerp(0.35, 1.0, near));
	Base = lerp(Base, Deep.rgb * 0.35, line1 * broken * 0.85);
	// frost lies in patches; what shines is slippery
	float frost = smoothstep(0.52, 0.76, big + fine * 0.10) * (flat_ ? 0.34 : 0.16) + edge * 0.50;
	Base = lerp(Base * Base * float3(0.86, 0.90, 0.94), lerp(Top.rgb, 1.0, 0.45) * 0.82, saturate(frost));
	Rough = lerp(0.10, 0.62, saturate(frost)) + line1 * 0.2 * has;
	Nrm = T.Bump(n, P, (T.Fbm(q * 2.6) * 1.6 + fine * 0.22) * near, 0.9);
	glow = ice * ice * (AmbSky.rgb * 0.30 + SunCol.rgb * (wrap * 0.16 + through * 0.55)) * (0.5 + depth);
	if (kind == 4) { float pulse = 0.5 + 0.5 * sin(Tm * 5.0); glow += Accent.rgb * edge * (0.35 + 0.5 * pulse) + float3(0.10, 0.55, 0.75) * 0.16; Base = lerp(Base, float3(0.35, 0.85, 1.0), 0.35); }
	if (kind == 3) { Base = lerp(Base, Base * float3(1.0, 0.90, 0.80), 0.6); }
	if (kind == 5) { Rough = lerp(Rough, 0.06, 0.6); Base = lerp(Base, Top.rgb, 0.25); }
	// the rim of a slide is painted, so that it can be read at 80 km/h
	float side = abs(A.y);
	float rim = smoothstep(0.895, 0.905, side) * smoothstep(0.975, 0.965, side) * step(0.5, C.g);
	float dash = step(0.30, frac(A.x / 3.0));
	Base = lerp(Base, Accent.rgb * float3(0.85, 0.42, 0.10), rim * dash); Rough = lerp(Rough, 0.5, rim);
	// faint arrows down the middle: the way on
	float2 g = float2(A.y * 3.2, frac(A.x / 9.0) * 9.0 - 2.0);
	float chev = smoothstep(0.17, 0.11, abs(g.y + abs(g.x) * 0.9 - 0.4)) * step(abs(g.x), 0.75) * step(0.001, abs(A.x) + abs(A.y)) * step(0.5, C.g);
	Base = lerp(Base, lerp(Top.rgb, 1.0, 0.9), chev * 0.50);
}
else if (kind == 1)
{
	// ---- snow
	float lump = T.Fbm(q * 1.7);
	Base = lerp(float3(0.70, 0.80, 0.92), float3(0.90, 0.94, 0.98), lump) * lerp(1.0, 0.72, depth);
	Rough = 0.88; Spec = 0.25;
	Nrm = T.Bump(n, P, (lump * 5.0 + T.Noise(q * 26.0) * 0.35 * near), 0.8);
	float spark = step(0.985, T.Hash1(floor(q * 55.0))) * near;
	glow = spark * SunCol.rgb * 0.6 + AmbSky.rgb * 0.05;
}
else if (kind == 2)
{
	// ---- jelly: lit from inside
	float3 tint = float3(1.0, 0.16, 0.42);
	Base = tint * 0.10; Rough = 0.08; Spec = 0.6;
	float bub = smoothstep(0.74, 0.82, T.Noise(q * 3.4 - float3(look * 0.3, 0)));
	glow = tint * tint * (AmbSky.rgb * 0.9 + SunCol.rgb * (wrap * 0.55 + through * 0.9)) + tint * (0.07 + bub * 0.14 + Live.z * 0.8);
	glow += lerp(tint, 1.0, 0.6) * AmbSky.rgb * f * 0.7 + tint * edge * 0.12;
}
else if (kind == 6)
{
	// ---- boost: arrows that run ahead of you. A.x along 0..1 of the pad in metres, A.y across
	float w = frac((A.x - Tm * 5.0) / 1.25 + abs(A.y) * 0.75);
	float a = smoothstep(0.0, 0.06, w) * smoothstep(0.55, 0.49, w) * step(abs(A.y), 0.94);
	Base = lerp(float3(0.03, 0.03, 0.05), Accent.rgb, a); Rough = 0.35;
	glow = Accent.rgb * a * 2.6;
}
else if (kind == 8)
{
	float2 c = floor(A * float2(1.0, 1.0) * 1.0);
	float k = frac((c.x + c.y) * 0.5) * 2.0;
	Base = lerp(float3(0.02, 0.02, 0.03), float3(0.88, 0.88, 0.86), k); Rough = 0.55;
	glow = Base * (AmbSky.rgb * 0.12 + Live.z * 0.3);
}
else if (kind == 9)
{
	// ---- lamps and marks
	float3 on = lerp(float3(0.16, 0.55, 0.85), Accent.rgb, Live.y);
	Base = on * 0.4; Rough = 0.4;
	glow = on * (0.5 + 2.6 * Live.z);
}
else if (kind == 10)
{
	// ---- a pole with stripes, like at a level crossing
	float k = step(0.5, frac((q.x + q.y * 0.6 + q.z * 0.6) / 1.1));
	Base = lerp(float3(0.86, 0.84, 0.80), float3(0.72, 0.05, 0.04), k); Rough = 0.38;
	glow = Base * AmbSky.rgb * 0.05;
}
else
{
	// ---- icebergs far away
	float lay = T.Noise(float3(q.xy * 0.03, q.z * 0.35));
	Base = lerp(Deep.rgb * 0.8 + 0.12, lerp(Top.rgb, 1.0, 0.55), saturate(C.g * 0.8 + n.z * 0.45 + (lay - 0.5) * 0.4));
	Base = lerp(Base, float3(0.88, 0.92, 0.97), smoothstep(0.35, 0.75, n.z));
	Rough = 0.6;
	glow = Deep.rgb * (AmbSky.rgb * 0.22 + SunCol.rgb * through * 0.25) * (1.0 - saturate(n.z));
}
glow += lerp(Top.rgb, 1.0, 0.5) * AmbSky.rgb * f * (kind == 1 || kind > 9 ? 0.06 : 0.26);
glow += Live.z * (kind < 6 && kind != 2 ? Accent.rgb * 0.35 : 0.0);
// what is not there any more goes in pieces
Cut = Live.x >= 0.999 ? 1.0 : (Live.x > T.Noise(q * 4.5) * 0.9 + 0.05 ? 1.0 : 0.0);
return max(glow, 0.0);
