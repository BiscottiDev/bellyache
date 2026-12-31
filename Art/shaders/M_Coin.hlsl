//! model DefaultLit
//! flags instanced worldnormal
//! in N VertexNormal
//! in C Colour
//! in AO ColourAlpha
//! global AmbSky AmbGround SunDir SunCol
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Metal float Metallic
#include "common.hlsl"
// Gold in flight. Real metal is as dark as what it mirrors, and that is deep water most of the time; so a coin brings its own sky along.
float3 V = normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative);
float3 n = normalize(N), r = reflect(-V, n);
float3 gold = T.Srgb(float3(1.00, 0.72, 0.24));
// blue light on yellow metal would be green: only as much of its colour as the eye forgives
float3 above = lerp(AmbSky.rgb, dot(AmbSky.rgb, float3(0.3, 0.5, 0.2)), 0.82), below = lerp(AmbGround.rgb, dot(AmbGround.rgb, float3(0.3, 0.5, 0.2)), 0.82);
float worn = lerp(0.55, 1.0, saturate(AO * 1.25 - 0.15));
float3 sky = lerp(below * 0.85, above * 1.75, smoothstep(-0.45, 0.60, r.z));
float s = saturate(dot(r, SunDir.xyz));
float3 sun = SunCol.rgb * SunDir.w * (pow(s, 70.0) * 5.0 + pow(s, 7.0) * 0.55);
float rim = pow(1.0 - saturate(dot(n, V)), 3.0);
Base = gold * float3(0.55, 0.42, 0.30) * worn; Rough = 0.34; Metal = 0.35;
return (gold * (sky * 0.95 + sun) + lerp(gold, float3(1, 1, 1), 0.4) * above * rim * 0.55) * worn;
