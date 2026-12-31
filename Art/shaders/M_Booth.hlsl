//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! param Pic texture /Engine/EngineResources/Black.Black colour
//! param Look vector 1.0,0,0,1
//! param Edge vector 0.56,0.89,1.0,0
//! out Op float Opacity
#include "common.hlsl"
// A picture from the photo studio: light in rgb, a = 1 where there is nothing.
// Look: r how bright, g how much of the lower edge melts away, b silhouette, a size of the picture for sharpness. Edge: outline, a how strong
// The film is two or three times as large as the picture on the screen and has no smoothing of its own. Every grain is developed by
// itself and averaged afterwards: the other way round one bright grain at an edge outshines its neighbours, and the edge has steps
float2 size;
Pic.GetDimensions(size.x, size.y);
float2 dx = ddx(U), dy = ddy(U);
float lod = max(0.0, log2(max(length(dx * size), length(dy * size)) * 0.25) + 0.25);
float3 sum = 0.0;
float a = 0.0;
for (int gy = 0; gy < 4; ++gy) for (int gx = 0; gx < 4; ++gx)
{
	float2 o = (float2(gx, gy) - 1.5) * 0.32;
	float4 t = Pic.SampleLevel(PicSampler, U + dx * o.x + dy * o.y, lod);
	// glass and light do not cover anything by themselves
	float k = max(saturate(1.0 - t.a), saturate(dot(t.rgb, float3(0.3, 0.6, 0.1)) * 1.6 - 0.02));
	float3 g = max(t.rgb, 0.0) / max(k, 0.02) * Look.r;
	// the same soft shoulder as film
	g = (g * (2.51 * g + 0.03)) / (g * (2.43 * g + 0.59) + 0.14);
	sum += sqrt(g) * k;
	a += k;
}
float3 c = sum / max(a, 1e-3);
c *= c;
a /= 16.0;
c = lerp(c, float3(0.010, 0.030, 0.050), Look.b);
if (Edge.a > 0.0)
{
	float2 px = float2(ddx(U.x), ddy(U.y)) * 3.0;
	float o = 0.0;
	for (int i = 0; i < 8; ++i) { float s, k; sincos(i * 0.785398, s, k); o = max(o, 1.0 - Pic.SampleLevel(PicSampler, U + float2(k, s) * px, lod + 1.0).a); }
	o = saturate(o) * Edge.a;
	c = lerp(Edge.rgb, c, a / max(a + o * (1.0 - a), 1e-3));
	a = a + o * (1.0 - a);
}
if (Look.g > 0.0) a *= smoothstep(1.0, 1.0 - Look.g, U.y);
Op = a * ColA;
return max(c, 0.0);
