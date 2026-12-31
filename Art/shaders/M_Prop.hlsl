//! model DefaultLit
//! flags instanced worldnormal
//! in WP World
//! in N VertexNormal
//! in C Colour
//! in AO ColourAlpha
//! in U UV 0
//! in RM UV 1
//! in KG UV 2
//! param State vector 0,1,0,0 [prim 0]
//! param Tint vector 1,1,1,0 [prim 4]
//! global Weather AmbSky SunDir
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Metal float Metallic
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
#include "prop.hlsl"
// State: frost, daylight, wet, how much it glows by itself (lamps at night). Tint.a: 1 = use the tint
float3 P = WSDemote(WP), n = normalize(N);
float px = max(length(ddx(U)), length(ddy(U)));
FStuff s = G.Make(lerp(C, C * Tint.rgb, Tint.a), AO, U, KG.x, RM.x, RM.y, n, P, px);
float day = State.y;
// wet things are darker and shine
float wet = saturate(State.z);
s.Base *= lerp(1.0, 0.62, wet * (1.0 - s.Metal));
s.Rough = lerp(s.Rough, 0.12, wet * 0.75);
// frost comes from the edges, snow from above
float rime = T.Fbm(float3(U * 38.0, 3.0));
float frost = smoothstep(0.75, 0.25, rime + (1.0 - State.x) * 1.1 - saturate(n.z) * 0.25);
s.Base = lerp(s.Base, float3(0.62, 0.76, 0.88), frost * 0.85);
s.Rough = lerp(s.Rough, 0.55, frost);
s.Metal *= 1.0 - frost;
float snow = smoothstep(0.55, 0.80, n.z + (rime - 0.5) * 0.35) * saturate(Weather.x * 1.4 - 0.2) * day * saturate(AO * 1.6 - 0.6) * (KG.x >= 6.99 && KG.x < 8.0 ? 0.0 : 1.0);
s.Base = lerp(s.Base, float3(0.80, 0.86, 0.94), snow);
s.Rough = lerp(s.Rough, 0.75, snow);
s.Metal *= 1.0 - snow;
Base = s.Base; Rough = s.Rough; Metal = s.Metal; Nrm = s.N;
Occ = AO * day;
float3 light = T.Srgb(C) * KG.y * (1.0 + State.w * 5.0) * (1.0 - frost * 0.6);
if (View.UnlitViewmodeMask > 0.5) { Metal = 0.0; Base *= T.Shape(Nrm, SunDir.xyz); }
return light + s.Base * s.Sheen * pow(1.0 - saturate(dot(n, normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative))), 3.0) * AmbSky.rgb * 0.35 * day;
