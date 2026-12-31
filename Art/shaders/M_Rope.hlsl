//! model DefaultLit
//! flags worldnormal
//! in WP World
//! in U UV 0
//! param State vector 0,1,0,0 [prim 0]
//! param Tint vector 0.16,0.16,0.18,3 [prim 4]
//! param B vector 0,0,0,1 [prim 8]
//! param C vector 0,0,0,100 [prim 12]
//! param D vector 0,0,0,0 [prim 16]
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Metal float Metallic
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
#include "prop.hlsl"
#include "rope.hlsl"
// B.a radius (cm), C.a length (cm), D.a glow, Tint.a what it is made of (kinds of prop.hlsl)
float3 way = Ro.Way(U.y, B.xyz, C.xyz, D.xyz);
float3 n = Ro.Out(way, U.x), P = WSDemote(WP);
float2 uv = float2(U.x * 6.2832 * B.a, U.y * C.a) * 0.01;
float px = max(length(ddx(P)), length(ddy(P))) * 0.01;
FStuff s = G.Make(Tint.rgb, 1.0, uv, floor(Tint.a) + 0.01, 0.55, floor(Tint.a) == 2.0 ? 1.0 : 0.0, n, P, px);
if (floor(Tint.a) == 3.0)
{
	// a ribbed hose
	float rib = sin(uv.y * 900.0);
	s.Base *= 0.80 + 0.25 * rib * saturate(1.5 - px * 700.0);
	s.N = normalize(n + way * cos(uv.y * 900.0) * 0.35 * saturate(1.5 - px * 700.0));
	s.Rough = 0.42;
}
Base = s.Base; Rough = s.Rough; Metal = s.Metal; Nrm = s.N; Occ = State.y;
return T.Srgb(Tint.rgb) * D.a;
//! vertex
//! in L Local
//! in U UV 0
//! param B vector 0,0,0,1 [prim 8]
//! param C vector 0,0,0,100 [prim 12]
//! param D vector 0,0,0,0 [prim 16]
#include "rope.hlsl"
// the component stands upright at the start of the rope, so its space only needs a shift
return Ro.At(U.y, B.xyz, C.xyz, D.xyz) + Ro.Out(Ro.Way(U.y, B.xyz, C.xyz, D.xyz), U.x) * B.a - L;
