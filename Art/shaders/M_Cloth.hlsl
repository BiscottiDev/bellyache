//! model Cloth
//! flags skeletal worldnormal
//! in WP World
//! in N VertexNormal
//! in AO ColourAlpha
//! in A UV 0
//! in B UV 1
//! param Tint vector 0.10,0.14,0.22,0 [prim 0]
//! param Scarf vector 0.75,0.16,0.08,0 [prim 4]
//! param More vector 0.5,0,0,1 [prim 8]
//! global SunDir
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Fuzz float3 Subsurface
//! out Cloth float Custom0
//! out Occ float Occlusion
//! out Spec float Specular
//! out Nrm float3 Normal
#include "common.hlsl"
float3 r = float3(A, B.x);
float3 n = normalize(N), P = WSDemote(WP);
float px = max(length(ddx(P)), length(ddy(P)));
float near = sat(1.4 - px * 2.4);
bool bEnd = r.z < 0.715 && r.x > 0.12;                               // the hanging ends run down, the rest runs around
float2 uv = bEnd ? float2(r.y * 1.05 - r.x * 0.2, r.z) : float2(r.z, atan2(r.y, r.x) * 0.185);
// stitches: rows of little v shapes
float2 g = uv / float2(0.0095, 0.0068);
float col = floor(g.x), fx = frac(g.x) - 0.5;
float yy = g.y + abs(fx) * 1.5;
float strand = 1.0 - pow(abs(frac(yy) - 0.5) * 2.0, 2.2);
float wale = 1.0 - pow(abs(fx) * 2.0, 3.0);
float h = strand * wale;
n = T.Bump(n, P, h * 0.13 * near, 1.0);
float along = bEnd ? r.z : 0.0;
float stripe = bEnd ? step(0.5, frac(r.z * 21.0)) * step(r.z, 0.625) : 0.0;
float3 c = lerp(Scarf.rgb, float3(0.86, 0.82, 0.74), stripe * 0.92);
c *= lerp(1.0, 0.62 + 0.55 * h, near) * (0.90 + 0.20 * T.Noise(r * 60.0));
float wet = sat(Tint.a);
float snow = sat(Scarf.a) * smoothstep(0.2, 0.8, normalize(N).z + (T.Noise(r * 60.0) - 0.5));
c = lerp(c * lerp(1.0, 0.58, wet), float3(0.90, 0.94, 0.98), snow);
c = lerp(c, float3(0.58, 0.78, 0.90), More.z * 0.7);
Base = c;
Rough = lerp(0.92, 0.55, wet);
Fuzz = c * 0.6 + 0.02;
Cloth = 0.9 * (1.0 - wet * 0.7);
Spec = 0.25;
Occ = AO * lerp(1.0, 0.75 + 0.25 * h, near) * More.a;
Nrm = n;
if (View.UnlitViewmodeMask > 0.5) { Base *= T.Shape(Nrm, SunDir.xyz); }
return float3(1.0, 0.92, 0.80) * More.y * 0.8;
