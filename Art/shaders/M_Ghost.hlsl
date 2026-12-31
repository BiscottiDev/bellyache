//! model Unlit
//! blend Premultiplied
//! flags worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in Tm Time
//! param Tint vector 0.2,1,0.5,1 [prim 4]
//! out Op float Opacity
#include "common.hlsl"
// something that is about to be put down: only light so far
float3 n = normalize(N), v = normalize(V);
float z = WSDemote(WP).z;
float f = pow(1.0 - abs(dot(n, v)), 1.7), s = 0.70 + 0.30 * sin(z * 0.42 - Tm * 6.0), sweep = pow(saturate(1.0 - abs(frac(z * 0.004 - Tm * 0.35) - 0.5) * 9.0), 2.0);
float a = (0.13 + f * 0.75) * s + sweep * 0.25;
Op = a * 0.42;
return Tint.rgb * a * 1.7;
