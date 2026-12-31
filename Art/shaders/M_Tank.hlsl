//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! in Tm Time
//! param Size vector 480,40,0,0
//! param Fill vector 0.4,0,0,0
//! param Look vector 0,0.3,0,0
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
// The tank on the screen: a glass tube lying down. Fill: x how full, y how far the front leans, z how high its waves are, w their phase. Look: x full (glows), y bubbles, z hot, w pouring out
float2 S = Size.xy, p = (U - 0.5) * S, h = S * 0.5 - 1.0;
float px = max(length(ddx(p)), 1e-4), wall = h.y * 0.17;
float d = Mx.Box(p, h, h.y), di = d + wall, body = saturate(0.5 - d / px), inner = saturate(0.5 - di / px);
float ny = clamp(p.y / (h.y - wall), -1.0, 1.0), round_ = sqrt(saturate(1.0 - ny * ny));
float4 O = float4(0.020, 0.075, 0.115, 0.58 * body);
O.rgb += 0.05 * smoothstep(0.2, 1.0, ny);
float L = S.x - 2.0 * wall - 2.0, x0 = -h.x + wall;
float full = Fill.x, edge = x0 + L * full + Fill.y * -ny * 9.0 + Fill.z * (sin(p.y * 0.17 + Fill.w) + 0.5 * sin(p.y * 0.33 - Fill.w * 1.7)) * 4.0 + (1.0 - round_) * 5.0 * step(full, 0.985);
edge = full < 0.002 ? -1e4 : max(edge, x0 + min(6.0, L * full * 2.0));
float liq = inner * saturate(0.5 - (p.x - edge) / px);
if (liq > 0.0)
{
	float t = saturate((p.x - x0) / max(L * full, 1.0));
	float n = Texture3DSampleLevel(Noise, NoiseSampler, float3(p.x * 0.004 + Tm * 0.020 - Look.w * Tm * 0.35, p.y * 0.006, Tm * 0.030), 0).r, n2 = Texture3DSampleLevel(Noise, NoiseSampler, float3(p.x * 0.011 - Tm * 0.05 - Look.w * Tm * 0.8, p.y * 0.020 + 0.3, Tm * 0.06), 0).r;
	float3 c = Mx.At(saturate(t + (n - 0.5) * 0.10 * saturate(full * 3.0)), 0.028, C0, C1, C2, C3, C4, C5);
	c *= 0.62 + 0.30 * round_ + (n2 - 0.5) * 0.30;
	c += c * 0.75 * smoothstep(0.30, 0.80, ny) * smoothstep(1.02, 0.86, ny);                 // light bundled at the bottom
	c += 0.16 * smoothstep(-0.25, -0.95, ny);
	c += Mx.Fizz(p, Tm, h.y * 0.62, 0.22 + 0.5 * Look.y) * 0.42;
	c = lerp(c, float3(1.0, 1.0, 1.0), 0.55 * smoothstep(3.0, 0.4, abs(p.x - edge + 1.6)) * round_);
	c += c * Look.x * (0.22 + 0.16 * sin(Tm * 5.0)) + float3(0.30, 0.10, 0.0) * Look.z * (0.4 + 0.6 * n2) * smoothstep(0.7, 1.0, t);
	O = Mx.Over(float4(saturate(c), liq * 0.96), O);
}
// quarters, etched into the glass
float2 g = float2(frac((p.x - x0) / L * 4.0 + 0.5) - 0.5, ny);
O = Mx.Over(float4(0.92, 0.97, 1.0, 0.40 * saturate(0.9 - abs(g.x) * L / 4.0 / px) * smoothstep(0.42, 0.5, ny) * inner * step(abs(p.x), h.x - h.y)), O);
// the glass itself: two reflections and a bright rim
float ends = smoothstep(h.x - h.y * 0.35, h.x - h.y * 1.4, abs(p.x));
float gl = smoothstep(0.17, 0.02, abs(ny + 0.60)) * (0.55 + 0.45 * smoothstep(0.1, 0.0, abs(frac(p.x / 170.0 + 0.2) - 0.5) - 0.38)) * ends;
O = Mx.Over(float4(1.0, 1.0, 1.0, 0.44 * gl * body), O);
float rim = saturate(0.5 + (d + 1.5) / px) * body, wallk = smoothstep(-wall, 0.0, d) * body;
O = Mx.Over(float4(0.72, 0.90, 1.0, 0.10 * wallk + rim * (0.34 + 0.40 * saturate(-p.y / h.y))), O);
O.rgb = lerp(O.rgb, float3(1.0, 0.80, 0.42), rim * Look.x * (0.6 + 0.3 * sin(Tm * 5.0)));
Op = saturate(O.a) * ColA;
return T.Srgb(O.rgb);
