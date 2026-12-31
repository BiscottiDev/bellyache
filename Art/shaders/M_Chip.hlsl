//! model Subsurface
//! flags instanced worldnormal
//! in N VertexNormal
//! in WP World
//! in Lit Inst3 0
//! in Deep Inst3 3
//! in Lc Local
//! param IceM texture /Game/Tip/Tex/T_ice_m mask
//! global SunDir SunCol AmbSky
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Nrm float3 Normal
//! out Under float3 Subsurface
//! out Thick float Opacity
float3 n = normalize(N), V = normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative);
float3 m = IceM.Sample(IceMSampler, (Lc.xy + Lc.z * 0.6) * 0.012).rgb;
float rim = pow(1.0 - saturate(dot(n, V)), 2.0), through = pow(saturate(dot(-V, SunDir.xyz) * 0.5 + 0.5), 3.0);
Base = lerp(Lit * 0.55, float3(0.86, 0.94, 1.0), 0.22 + 0.35 * m.g + rim * 0.25);
Rough = 0.16 + 0.25 * m.b;
Nrm = normalize(n + (m - 0.5) * 0.25);
Under = Lit * 0.4;
Thick = 0.4;
return lerp(Deep, Lit, 0.55 + rim * 0.45) * (AmbSky.rgb * 0.55 + SunCol.rgb * (0.16 + 0.7 * through)) + Lit * m.r * AmbSky.rgb * 0.5;
