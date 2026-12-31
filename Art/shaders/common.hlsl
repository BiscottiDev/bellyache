#define sat(x) saturate(x)
// inside a custom node functions need a home
struct FTip
{
	float Hash1(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
	float3 Hash3(float3 p) { p = float3(dot(p, float3(127.1, 311.7, 74.7)), dot(p, float3(269.5, 183.3, 246.1)), dot(p, float3(113.5, 271.9, 124.6))); return frac(sin(p) * 43758.5453123); }
	float2 Hash2(float2 p) { return frac(sin(float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)))) * 43758.5453); }
	float Noise(float3 x)
	{
		float3 i = floor(x), f = frac(x);
		f = f * f * (3.0 - 2.0 * f);
		return lerp(lerp(lerp(Hash1(i), Hash1(i + float3(1, 0, 0)), f.x), lerp(Hash1(i + float3(0, 1, 0)), Hash1(i + float3(1, 1, 0)), f.x), f.y),
			lerp(lerp(Hash1(i + float3(0, 0, 1)), Hash1(i + float3(1, 0, 1)), f.x), lerp(Hash1(i + float3(0, 1, 1)), Hash1(i + float3(1, 1, 1)), f.x), f.y), f.z);
	}
	float Fbm(float3 x) { return Noise(x) * 0.533 + Noise(x * 2.03 + 7.1) * 0.267 + Noise(x * 4.09 + 3.7) * 0.133 + Noise(x * 8.21 + 1.3) * 0.067; }
	float3 Srgb(float3 c) { return pow(max(c, 0.0), 2.2); }
	float3 Lift(float3 n, float3 up, float2 slope, float3 ax, float3 ay) { return normalize(n - ax * slope.x - ay * slope.y); }
	float Luma(float3 c) { return dot(c, float3(0.30, 0.59, 0.11)); }
	/** Things frozen in the ice are drawn without lights; this gives them some shape */
	float Shape(float3 n, float3 sun) { float l = saturate(dot(n, sun) * 0.5 + 0.5); return 0.30 + 0.62 * l * l + 0.22 * saturate(n.z * 0.5 + 0.5); }
	/** Bends a normal by the change of a height, both seen from the pixel (no tangents needed) */
	float3 Bump(float3 n, float3 p, float h, float strength)
	{
		float3 dx = ddx(p), dy = ddy(p);
		float hx = ddx(h), hy = ddy(h);
		float3 r1 = cross(dy, n), r2 = cross(n, dx);
		float det = dot(dx, r1);
		float3 g = sign(det) * (hx * r1 + hy * r2);
		return normalize(abs(det) * n - strength * g);
	}
};
FTip T;
