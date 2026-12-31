//! model Unlit
//! blend Premultiplied
//! flags twosided worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in Q UV 0
//! in K UV 1
//! in E UV 3
//! in C Colour
//! in SD SceneDepth
//! in PD PixelDepth
//! in Tm Time
//! param Night scalar 0
//! param Burn scalar 0
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global AmbSky
//! out Op float Opacity
#include "common.hlsl"
// Light that can be seen. K.y 0: a halo around a lamp, always facing you (Q -1..1). 1: a cone in the drifting snow (Q: around, down). E.x: when it goes on
float on = smoothstep(E.x - 0.6, E.x + 0.4, Burn) * Night;
Op = 0.0;
if (on < 0.002) return 0.0;
float3 P = WSDemote(WP) * 0.01;
if (K.y < 0.5)
{
	float r = length(Q), g = saturate(1.0 - r);
	float2 q = abs(Q);
	float rays = smoothstep(0.030, 0.0, q.y) * pow(saturate(1.0 - q.x), 2.5) + 0.6 * smoothstep(0.022, 0.0, q.x) * pow(saturate(1.0 - q.y), 3.0);
	return C * on * (pow(g, 3.0) * 0.16 + pow(g, 9.0) * 1.3 + rays * 0.22) * saturate((SD - PD) / 60.0) * smoothstep(60.0, 400.0, PD);
}
float3 n = normalize(N), v = normalize(V);
float side = abs(dot(n, v)), soft = saturate((SD - PD) / 160.0) * smoothstep(80.0, 700.0, PD);
// snow that drifts through it
float a = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.021 - Tm * float2(0.036, 0.020), P.z * 0.020 + Tm * 0.022), 0).r * 0.65 + Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.062 - Tm * float2(0.105, 0.055), P.z * 0.058 + Tm * 0.068), 0).r * 0.35;
float down = Q.y;
return C * on * side * side * pow(saturate(1.0 - down), 1.35) * (0.62 + 0.75 * smoothstep(0.34, 0.70, a)) * soft * 0.13;
//! vertex
//! in Q UV 0
//! in K UV 1
float3 to = ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition;
float far = length(to), size = max(K.x * 50.0, far * 0.0052);
return K.y > 0.5 ? float3(0, 0, 0) : ResolvedView.ViewRight.xyz * Q.x * size + ResolvedView.ViewUp.xyz * Q.y * size + to / max(far, 1.0) * 45.0;
