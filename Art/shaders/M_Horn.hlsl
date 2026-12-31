//! model DefaultLit
//! flags skeletal worldnormal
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
//! out Occ float Occlusion
//! out Spec float Specular
//! out Nrm float3 Normal
#include "common.hlsl"
float3 r = float3(A, B.x);
float region = B.y;
float3 n = normalize(N);
float3 orange = float3(0.94, 0.33, 0.035), deep = float3(0.62, 0.15, 0.02);
float3 c = orange;
float rough = 0.42;
float grain = T.Noise(r * float3(60, 190, 190));
if (region < 1.25)
{
	// upper beak: one warm colour, lighter along the ridge
	c = lerp(orange, float3(1.0, 0.50, 0.09), smoothstep(0.850, 0.885, r.z) * 0.6);
	rough = 0.36;
}
else if (region < 1.75) { c = orange * float3(0.90, 0.80, 0.80); rough = 0.38; }
else
{
	// feet: soft rubbery paddles, a little darker under the soles and up the shin
	if (region < 2.25) { c = lerp(orange, deep, smoothstep(0.020, 0.004, r.z) * 0.45 + smoothstep(0.090, 0.15, r.z) * 0.5); rough = 0.50; }
	else if (region < 3.25) { c = float3(0.62, 0.16, 0.17); rough = 0.30; }
	else { c = float3(0.13, 0.012, 0.020); rough = 0.40; }
}
c *= 0.96 + 0.08 * grain;
float wet = sat(Tint.a);
c = lerp(c, float3(0.55, 0.76, 0.90), More.z * 0.7);
Base = c * lerp(1.0, 0.75, wet);
Rough = lerp(rough, 0.16, wet * 0.8);
Spec = 0.45;
Occ = AO * More.a;
Nrm = n;
if (View.UnlitViewmodeMask > 0.5) { Base *= T.Shape(Nrm, SunDir.xyz); }
return float3(1.0, 0.92, 0.80) * More.y * 0.8;
