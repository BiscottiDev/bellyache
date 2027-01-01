//! model Unlit
//! blend Translucent
//! in WP World
//! in N VertexNormal
//! in V View
//! param Tint vector 0.30,0.72,1,0.18
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global SunDir SunCol AmbSky AmbGround
//! out Op float Opacity
#include "common.hlsl"
// A block of clear ice, and somebody in it. Tint: a: how much of it one sees where it is clearest
float3 P = WSDemote(WP) * 0.01, v = normalize(V), n = normalize(N);
if (dot(n, v) < 0.0) n = -n;
float px = max(length(ddx(P)), length(ddy(P))), near = saturate(1.4 - px * 7.0);
float4 a = Noise3.SampleLevel(Noise3Sampler, P * 0.16, 0), b = Noise3.SampleLevel(Noise3Sampler, (P - v * 0.7) * 0.10 + 0.4, 0), c = Noise3.SampleLevel(Noise3Sampler, (P - v * 1.7) * 0.075 + 0.8, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.9, 0);
n = normalize(n + (a.rgb - 0.5) * 0.35 + (fine.rgb - 0.5) * 0.20 * near);
float f = 0.05 + 0.95 * pow(1.0 - saturate(dot(n, v)), 4.0);
float3 r = reflect(-v, n), sky = lerp(AmbGround.rgb, AmbSky.rgb * 1.8, smoothstep(-0.3, 0.6, r.z));
// cracks on several levels, bubbles, and frost where somebody has breathed on it
float crack = smoothstep(0.016, 0.0, abs(b.g - 0.5)) * 0.7 + smoothstep(0.013, 0.0, abs(c.b - 0.5)) * 0.45 + smoothstep(0.02, 0.0, abs(a.r - 0.5)) * 0.35;
float bubbles = smoothstep(0.66, 0.74, Noise3.SampleLevel(Noise3Sampler, (P - v * 0.5) * 0.85, 0).r) * near;
float frost = smoothstep(0.54, 0.72, a.b + fine.g * 0.18 - 0.09 + smoothstep(0.5, 0.95, n.z) * 0.5);
float3 light = AmbSky.rgb * 1.15 + SunCol.rgb * 0.62;
Op = saturate(Tint.a + f * 0.75 + crack * 0.45 + bubbles * 0.35 + frost * 0.72);
float3 col = Tint.rgb * light * (0.55 + 0.7 * saturate(b.r)) + sky * f + light * (crack * 0.7 + bubbles * 0.5) + lerp(float3(0.72, 0.86, 1.0), 1.0, 0.4) * light * frost * 0.8;
return col + SunCol.rgb * pow(saturate(dot(r, SunDir.xyz)), 260.0) * 9.0;
