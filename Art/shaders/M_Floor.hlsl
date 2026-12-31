//! model DefaultLit
//! flags worldnormal
//! in WP World
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Nrm float3 Normal
#include "common.hlsl"
float3 P = WSDemote(WP);
float2 g = abs(frac(P.xy / 100.0 + 0.5) - 0.5) * 100.0;
float w = max(fwidth(P.x), fwidth(P.y));
float l = smoothstep(0.6 + w, 0.6, min(g.x, g.y));
Base = lerp(float3(0.42, 0.46, 0.50), float3(0.24, 0.28, 0.33), l);
Rough = 0.7;
Nrm = float3(0, 0, 1);
return 0;
