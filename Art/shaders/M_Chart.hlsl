//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! in Tm Time
//! param Size vector 1240,860,0,0
//! param I0 vector -1000,0,0,0
//! param I1 vector -1000,0,0,0
//! param I2 vector -1000,0,0,0
//! param I3 vector -1000,0,0,0
//! out Op float Opacity
#include "common.hlsl"
// An old sea chart: paper, blue washes, lines of equal depth, ripples around every island. I0..I3: xy middle, z radius, in units of the chart
float2 p = U * Size.xy;
float w = max(fwidth(p.x), 0.5);
float g1 = T.Fbm(float3(p * 0.012, 2.0)), g2 = T.Fbm(float3(p * 0.09, 5.0)), g3 = T.Noise(float3(p * 0.55, 9.0));
float3 c = lerp(float3(0.905, 0.845, 0.715), float3(0.965, 0.930, 0.840), g1) * (0.955 + 0.06 * g2 + 0.035 * g3);
// ---- how deep it is
float f = T.Fbm(float3(p * 0.0036 + 11.0, 0.5)) + 0.10 * T.Noise(float3(p * 0.016, 3.0));
float near_ = 1e9, isle = 0.0;
float4 Is[4] = { I0, I1, I2, I3 };
for (int i = 0; i < 4; ++i)
{
	float2 q = p - Is[i].xy;
	float d = length(q) - Is[i].z * (1.0 + 0.10 * sin(atan2(q.y, q.x) * 3.0 + i * 2.0) + 0.06 * sin(atan2(q.y, q.x) * 7.0 + i));
	near_ = min(near_, d);
}
f -= 0.30 * exp(-max(near_, 0.0) / 90.0);
float3 wash = float3(0.54, 0.71, 0.76);
float pool = smoothstep(0.34, 0.62, f);
c = lerp(c, c * wash * 1.18, pool * 0.75);
c = lerp(c, c * float3(0.40, 0.58, 0.68) * 1.25, smoothstep(0.55, 0.74, f) * 0.70);
// paint dries darker at its edge
c *= 1.0 - 0.10 * exp(-abs(f - 0.40) * 60.0) - 0.12 * exp(-abs(f - 0.60) * 70.0);
float3 ink = float3(0.22, 0.25, 0.30);
float steps = f * 15.0, fw = max(fwidth(steps), 1e-4), iso = abs(frac(steps) - 0.5);
float strong = step(0.5, frac(floor(steps) * 0.25 + 0.125) < 0.25 ? 1.0 : 0.0);
float contour = smoothstep(fw * (0.85 + strong * 0.5), fw * 0.25, 0.5 - iso) * (0.26 + 0.24 * strong);
c = lerp(c, ink, contour * smoothstep(0.0, 40.0, near_));
// ---- ripples along the coast, closer together near the ice
if (near_ > 0.0 && near_ < 74.0)
{
	float r = sqrt(near_ / 74.0) * 6.0;
	float rr = abs(frac(r) - 0.5), rw = max(fwidth(r), 1e-4);
	c = lerp(c, ink * float3(0.8, 1.1, 1.3), smoothstep(rw * 1.1, rw * 0.3, 0.5 - rr) * 0.50 * (1.0 - near_ / 74.0) * step(0.5, r));
}
c = lerp(c, float3(0.96, 0.95, 0.90), smoothstep(4.0, -10.0, near_) * 0.85);
// ---- folded twice each way, and carried in a pocket for a hundred years
float2 fold = abs(frac(U * float2(4.0, 2.0) + float2(0.0, 0.5)) - 0.5);
float2 fd = (0.5 - fold) * Size.xy / float2(4.0, 2.0);
float crease = exp(-fd.x * fd.x / 9.0) * step(0.03, U.x) * step(U.x, 0.97) + exp(-fd.y * fd.y / 9.0) * step(0.03, U.y) * step(U.y, 0.97);
c *= 1.0 - 0.12 * crease * (0.5 + g2) ;
c += 0.05 * (exp(-pow(fd.x - 5.0, 2.0) / 9.0) + exp(-pow(fd.y - 5.0, 2.0) / 9.0)) * g2;
float worn = exp(-dot(fd, fd) / 60.0);
c = lerp(c, float3(0.98, 0.95, 0.88), worn * 0.8);
// a cup stood here once
float cup = length(p - Size.xy * float2(0.885, 0.83));
c = lerp(c, c * float3(0.78, 0.62, 0.44), (smoothstep(5.0, 1.0, abs(cup - 46.0 - 2.0 * g2)) * 0.55 + smoothstep(47.0, 44.0, cup) * 0.06) * (0.35 + 0.65 * smoothstep(0.35, 0.6, T.Noise(float3(p * 0.03, 8.0)))));
// the edge: brown and a little eaten away
float2 e = min(p, Size.xy - p);
float edge = min(e.x, e.y) - 5.0 * (T.Fbm(float3(p * 0.045, 1.0)) - 0.15) - 3.0 * smoothstep(0.62, 0.80, T.Noise(float3(p * 0.021, 6.0))) * 3.0;
c *= lerp(float3(0.70, 0.56, 0.38), 1.0, smoothstep(-4.0, 46.0 + 40.0 * g1, edge));
// a lamp swings over the table
float2 lamp = Size.xy * (float2(0.42, 0.34) + 0.05 * float2(sin(Tm * 0.55), cos(Tm * 0.43)));
c *= lerp(float3(0.62, 0.66, 0.78), float3(1.06, 1.02, 0.94), exp(-dot((p - lamp) / Size.x, (p - lamp) / Size.x) * 3.0)) * (0.99 + 0.01 * sin(Tm * 13.0) * sin(Tm * 7.3));
Op = smoothstep(0.0, 1.5, edge) * ColA;
return T.Srgb(saturate(c));
