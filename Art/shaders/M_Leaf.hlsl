//! model TwoSidedFoliage
//! flags twosided instanced worldnormal
//! in WP World
//! in N VertexNormal
//! in S Side
//! in C Colour
//! in AO ColourAlpha
//! in U UV 0
//! in RM UV 1
//! in KG UV 2
//! param State vector 0,1,0,0 [prim 0]
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Through float3 Subsurface
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
#include "prop.hlsl"
// thin cloth in the wind: flags, pennants
float3 P = WSDemote(WP), n = normalize(N) * sign(S);
float px = max(length(ddx(U)), length(ddy(U)));
n = normalize(lerp(n, normalize(cross(ddx(P), ddy(P))) * sign(dot(cross(ddx(P), ddy(P)), n)), 0.65));
FStuff s = G.Make(C, AO, U, 4.0, RM.x, 0.0, n, P, px);
Base = s.Base; Rough = 0.9; Nrm = s.N; Occ = State.y;
Through = s.Base * 0.55;
return 0;
//! vertex
//! in U UV 0
//! in WP WorldNoOffset
//! in N VertexNormal
//! global Sea Weather
float x = saturate(U.x * 1.1), t = Sea.x, w = 0.35 + Weather.z * 0.65;
float3 P = WSDemote(WP);
float a = sin(U.x * 7.0 - t * (7.0 + 6.0 * w) + P.z * 0.012) * 0.60 + sin(U.x * 13.0 - t * (11.0 + 7.0 * w) + 1.7) * 0.25;
return normalize(N) * a * x * 9.0 * w + float3(0, 0, -1) * x * x * 14.0 * saturate(1.0 - w);
