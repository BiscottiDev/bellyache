//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! in Tm Time
//! param Look vector 0,0,0,0
//! param C0 vector 0.88,0.96,1.0,0
//! param C1 vector 0.30,0.76,1.0,0
//! param C2 vector 0.20,0.85,0.65,0
//! param C3 vector 0.64,0.47,1.0,0
//! param C4 vector 1.0,0.44,0.61,0
//! param C5 vector 0.33,0.40,1.0,0
//! out Op float Opacity
#include "common.hlsl"
// An iceberg engraved in copper and coloured by hand. Look: x its number (shape), y how much it is looked at, z 0 on paper .. 1 on dark glass, w how much of it shows
struct FIsle
{
	float H(float n) { return frac(sin(n * 127.1 + 3.7) * 43758.5453); }
	/** Corner i of 15: a few peaks above the water, broad shoulders under it, ending in a keel. All of it leans a little */
	float2 Corner(int i, float seed)
	{
		static const float2 At[15] = { float2(0.50, 0.24), float2(0.40, 0.45), float2(0.22, 0.52), float2(0.05, 0.62), float2(-0.14, 0.50), float2(-0.32, 0.42), float2(-0.50, 0.25),
			float2(-0.76, 0.02), float2(-0.74, -0.28), float2(-0.52, -0.56), float2(-0.20, -0.80), float2(0.14, -0.86), float2(0.46, -0.60), float2(0.72, -0.30), float2(0.78, 0.04) };
		float2 q = At[i];
		float a = H(seed + i * 7.3) - 0.5, b = H(seed * 1.7 + i * 3.1) - 0.5;
		if (i > 0 && i < 6)
		{
			// one of the five is the summit
			int peak = 1 + (int)(H(seed * 2.3) * 4.99);
			q.y += i == peak ? 0.24 + 0.10 * a : 0.16 * b;
			q.x += 0.10 * a;
		}
		else q += float2(0.15 * a, 0.17 * b) * (i == 0 || i == 6 ? 0.4 : 1.0);
		return q + float2((H(seed * 5.1) - 0.5) * 0.22 * q.y, 0.0);
	}
};
FIsle G;
float2 p = float2(U.x * 2.0 - 1.0, 1.0 - U.y * 2.0);
float w = max(fwidth(p.x), 1e-4);
float seed = Look.x, look = Look.y, glass = Look.z;
const float sea = 0.22;
const int N = 15;
// distance to the outline, and the facet we are in
float d = 1e9, sgn = 1.0, line_ = 1e9;
int facet = 0; float inner = 0.0;
float2 mid = float2(0.16 * (G.H(seed + 0.5) - 0.5), -0.04);
for (int i = 0; i < N; ++i)
{
	float2 a = G.Corner(i, seed), b = G.Corner((i + 1) % N, seed);
	float2 e = b - a, v = p - a, q = v - e * saturate(dot(v, e) / dot(e, e));
	d = min(d, dot(q, q));
	bool3 c = bool3(p.y >= a.y, p.y < b.y, e.x * v.y > e.y * v.x);
	if (all(c) || all(!c)) sgn = -sgn;
	// ridges run from the corners to the middle, with a second ring of edges half way
	float2 a2 = lerp(mid, a, 0.46 + 0.16 * G.H(seed + i * 5.9)), b2 = lerp(mid, b, 0.46 + 0.16 * G.H(seed + ((i + 1) % N) * 5.9));
	float2 r1 = a2 - a, r2 = b2 - a2, r3 = a2 - b;
	float2 q1 = p - a - r1 * saturate(dot(p - a, r1) / dot(r1, r1)), q2 = p - a2 - r2 * saturate(dot(p - a2, r2) / dot(r2, r2)), q3 = p - b - r3 * saturate(dot(p - b, r3) / dot(r3, r3));
	line_ = min(line_, min(dot(q1, q1), min(dot(q2, q2), dot(q3, q3))));
	float2 o = p - mid, oa = a - mid, ob = b - mid;
	if (oa.x * o.y - oa.y * o.x >= 0.0 && ob.x * o.y - ob.y * o.x < 0.0)
	{
		facet = i;
		float2 n2 = normalize(float2(-(b2 - a2).y, (b2 - a2).x));
		inner = dot(p - a2, n2) > 0.0 ? 1.0 : 0.0;
		if (inner < 0.5) { float2 n3 = float2(-(a2 - b).y, (a2 - b).x); inner = dot(p - b, n3) > 0.0 ? 0.0 : 0.5; }
	}
}
d = sgn * sqrt(d);
line_ = sqrt(line_);
float grain = T.Fbm(float3(p * 9.0, seed)), blot = T.Fbm(float3(p * 2.6, seed + 4.0));
// ---- which ice: older towards the bottom, never quite level
float t = saturate((0.74 - p.y + 0.07 * sin(p.x * 5.0 + seed) + 0.05 * (blot - 0.5)) / 1.60) * 6.0;
int k = (int)clamp(floor(t), 0.0, 5.0);
float3 cs[6] = { C0.rgb, C1.rgb, C2.rgb, C3.rgb, C4.rgb, C5.rgb };
float3 ice = lerp(cs[k], cs[min(k + 1, 5)], smoothstep(0.82, 1.0, frac(t)));
// ---- light from the upper left
float a0 = (facet + 0.5) / N * 6.2831853 + (inner - 0.4) * 1.5 + (G.H(seed + facet * 11.0 + inner * 5.0) - 0.5) * 1.1;
float lit = 0.5 + 0.5 * dot(float2(cos(a0), sin(a0)), normalize(float2(-0.55, 0.83)));
lit = lerp(lit, G.H(seed * 3.0 + facet * 2.0 + inner * 9.0), 0.25);
float under = smoothstep(sea + 0.008, sea - 0.008, p.y + 0.008 * sin(p.x * 26.0 + Tm * 1.4));
float3 c = ice * lerp(0.60, 1.12, lit);
// the sea takes the red out of it, more the deeper it is
float deep = under * saturate((sea - p.y) * 0.9 + 0.35);
c = lerp(c, dot(c, float3(0.30, 0.55, 0.15)) * float3(0.42, 0.86, 1.08), deep * 0.34);
c = lerp(c, c * float3(0.70, 0.88, 0.98), deep * 0.8);
c *= 0.90 + 0.22 * (grain - 0.5) + 0.16 * (blot - 0.5);
// paint gathers at the edge
c *= 1.0 - 0.30 * exp(min(d, 0.0) * 26.0) * (1.0 - glass * 0.5);
// glow from inside when it is looked at
c += ice * look * 0.30 * exp(-dot(p - mid, p - mid) * 2.2);
// ---- ink
float3 ink = lerp(float3(0.16, 0.17, 0.20), float3(0.03, 0.09, 0.14), glass);
float press = 0.7 + 0.6 * T.Noise(float3(p * 16.0, seed));
float ridge = smoothstep(0.0055 * press + w, 0.0020 * press, line_) * step(d, 0.0) * 0.55;
float hatch = smoothstep(0.30, 0.0, abs(frac((p.x + p.y) * 34.0) - 0.5) - 0.10 * (0.42 - lit)) * smoothstep(0.46, 0.26, lit) * step(d, 0.0) * 0.34;
float outline = smoothstep(0.011 * press + w, 0.0055 * press, abs(d));
c = lerp(c, ink, max(max(ridge, hatch), outline * 0.95));
float a = max(smoothstep(w, -w, d), outline * 0.95);
// ---- the sea: short strokes on both sides
float strokes = 0.0;
for (int j = 0; j < 4; ++j)
{
	float y = sea - j * 0.062 + 0.012 * sin(p.x * (15.0 - j * 2.0) + Tm * (1.2 - j * 0.2) + j * 2.0), reach = 0.98 - j * 0.10, from = 0.46 + j * 0.115 + 0.05 * G.H(seed + j);
	float one = smoothstep(max(0.0075, w * 1.1) + w, max(0.0075, w * 1.1) - w, abs(p.y - y) * 1.0) * smoothstep(reach, reach - 0.10, abs(p.x)) * (j == 0 ? 1.0 : smoothstep(from, from + 0.06, abs(p.x)));
	strokes = max(strokes, one);
}
strokes *= lerp(0.45, 1.0, smoothstep(-0.02, 0.03, d));
float3 seaInk = lerp(float3(0.17, 0.30, 0.42), float3(0.55, 0.80, 0.92), glass);
c = lerp(c, seaInk, strokes * 0.85 * (a > 0.5 ? 0.6 : 1.0));
a = max(a, strokes * 0.75);
// a soft light behind the one that is looked at
float halo = look * 0.40 * exp(-max(d, 0.0) * 5.0) * smoothstep(1.0, 0.7, length(p));
c = lerp(lerp(ice, 1.0, 0.5), c, saturate(a / max(a + halo * (1.0 - a), 1e-3)));
a = a + halo * (1.0 - a);
Op = saturate(a) * ColA * smoothstep(0.0, 0.25, Look.w * 1.25 - U.y);
return T.Srgb(saturate(c));
