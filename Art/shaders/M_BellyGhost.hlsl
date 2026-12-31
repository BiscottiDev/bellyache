//! model Unlit
//! blend Premultiplied
//! flags skeletal worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in Tm Time
//! param Tint vector 0.2,0.8,1,1
//! param Solid vector 0,0,0,0
//! out Op float Opacity
#include "common.hlsl"
// somebody who was here before you, and was faster. Solid.x: flat light instead of a body, for the ring on the ground
float3 n = normalize(N), v = normalize(V);
float z = WSDemote(WP).z;
float f = pow(1.0 - abs(dot(n, v)), 1.6), s = 0.82 + 0.18 * sin(z * 0.5 - Tm * 5.0);
float a = lerp((0.50 + f * 0.60) * s, 1.0, Solid.x) * Tint.a;
Op = saturate(a * 0.80);
return Tint.rgb * a * (0.55 + f * 0.9 + Solid.x * 0.5);
