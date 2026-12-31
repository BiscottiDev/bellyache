//! model Unlit
//! blend Translucent
//! flags instanced worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in C Colour
//! in AO ColourAlpha
//! param State vector 0,1,0,0 [prim 0]
//! global SunDir SunCol AmbSky AmbGround Weather
//! out Op float Opacity
#include "common.hlsl"
// thin glass: a tint, the sky in its surface and one hard glint
float3 n = normalize(N), v = normalize(V);
if (dot(n, v) < 0.0) n = -n;
float3 r = reflect(-v, n);
float f = 0.05 + 0.95 * pow(1.0 - saturate(dot(n, v)), 5.0);
float3 sky = lerp(AmbGround.rgb, AmbSky.rgb * 1.6, smoothstep(-0.25, 0.45, r.z));
float s = pow(saturate(dot(r, SunDir.xyz)), 420.0) * 26.0 + pow(saturate(dot(r, SunDir.xyz)), 40.0) * 0.45;
float3 c = T.Srgb(C);
float day = State.y;
float rime = smoothstep(0.35, 0.85, State.x);
Op = saturate(f + 0.16 + (1.0 - T.Luma(C)) * 0.30 + rime * 0.5 + saturate(s) * 0.7);
return (c * (AmbSky.rgb * 0.45 + SunCol.rgb * 0.22) * (1.0 - f) + sky * f + SunCol.rgb * s) * day + rime * AmbSky.rgb * 0.5;
