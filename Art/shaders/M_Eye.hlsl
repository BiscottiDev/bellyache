//! model DefaultLit
//! flags skeletal worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in A UV 0
//! in B UV 1
//! param Tint vector 0.10,0.14,0.22,0 [prim 0]
//! param Scarf vector 0.75,0.16,0.08,0 [prim 4]
//! param More vector 0.5,0,0,1 [prim 8]
//! global SunDir SunCol AmbSky
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// A: across and up from the middle of the gaze, B.x: towards the gaze
float a = degrees(acos(clamp(B.x, -1.0, 1.0)));
float turn = atan2(A.y, A.x);
float px = max(length(ddx(A)), length(ddy(A))) * 57.3;
float soft = max(px, 0.8);
float iris = 74.0, pupil = lerp(38.0, 54.0, sat(More.x));             // almost all pupil, with a warm brown glow around it
float ray = T.Noise(float3(turn * 9.0, 1.0, a * 0.05)) * 0.6 + T.Noise(float3(turn * 23.0, 4.0, a * 0.12)) * 0.4;
float3 amber = lerp(float3(0.012, 0.008, 0.010), float3(0.115, 0.045, 0.022), sat((a - pupil) / 24.0) * (0.75 - 0.6 * A.y) + ray * 0.10);
float3 c = float3(0.40, 0.36, 0.33) * lerp(1.0, 0.45, smoothstep(74.0, 90.0, a));
c = lerp(amber, c, smoothstep(iris - soft, iris + soft, a));
c *= 1.0 - 0.82 * smoothstep(5.0, 0.0, abs(a - iris + 2.0));       // the dark ring around the iris
c = lerp(float3(0.004, 0.004, 0.006), c, smoothstep(pupil - soft, pupil + soft, a));
Base = c;
Rough = 0.07;
Spec = 0.7;
Occ = lerp(1.0, 0.55, smoothstep(0.1, 0.7, A.y)) * More.a;         // the lid throws a little shade
float3 n = normalize(N);
Nrm = n;
// a window of sky in every eye, wherever the light is: without it they look dead
float3 v = normalize(V);
float3 h = normalize(reflect(-v, n));
float2 k = A - float2(-0.24, 0.32);
float spark = smoothstep(0.215 + px * 0.01, 0.185 - px * 0.004, length(k)) + 0.55 * smoothstep(0.105, 0.080, length(A - float2(0.27, -0.27)));
if (View.UnlitViewmodeMask > 0.5) { Base *= T.Shape(Nrm, SunDir.xyz); }
return (SunCol.rgb * 0.8 + AmbSky.rgb * 0.8) * spark * 0.9 * More.a + AmbSky.rgb * 0.05 * sat(h.z) + float3(1.0, 0.92, 0.80) * More.y * 0.5;
