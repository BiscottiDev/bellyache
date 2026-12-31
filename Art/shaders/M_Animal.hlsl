//! model DefaultLit
//! flags instanced worldnormal
//! in WP World
//! in N VertexNormal
//! in C Colour
//! in AO ColourAlpha
//! in U UV 0
//! in RM UV 1
//! in KG UV 2
//! in L Local
//! param State vector 0,1,1,0 [prim 0]
//! global AmbSky
//! param Wing vector 0,0,0,0 [prim 12]
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// State: -, daylight, wet, glow
float3 P = WSDemote(WP), n = normalize(N);
float region = RM.y, kind = floor(KG.x + 0.01);
float px = max(length(ddx(P)), length(ddy(P))), near = saturate(1.5 - px * 0.7);
float3 c = T.Srgb(C);
float3 q = L * 0.01;
float g = T.Noise(q * 38.0), f = T.Noise(q * float3(60, 210, 210));
Rough = RM.x; Spec = 0.4;
if (region > 0.5 && region < 1.5) { Rough = 0.05; Spec = 0.8; }
else if (region > 1.5 && region < 2.5) c *= 0.85 + 0.3 * g;
else if (kind > 11.5) { c *= 0.90 + 0.10 * g + (f - 0.5) * 0.22 * near; n = T.Bump(n, P, f * 0.12 * near, 1.0); }
else { c *= 0.92 + 0.16 * g; n = T.Bump(n, P, g * 0.10 * near, 1.0); }
float wet = saturate(State.z);
Base = c * lerp(1.0, 0.72, wet); Rough = lerp(Rough, min(Rough, 0.18), wet);
Occ = AO * State.y; Nrm = n;
// the star whale has a light of its own around it, like a hand in front of a lamp
float rim = 1.0 - saturate(dot(n, normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative)));
// every eye has a window of sky in it, up to the left; without it they look dead
float3 v = normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative), h = normalize(reflect(-v, n));
float3 left = normalize(cross(v, float3(0, 0, 1)));
float spark = region > 0.5 && region < 1.5 ? smoothstep(0.90, 0.94, dot(h, normalize(v * 0.45 + float3(0, 0, 0.75) - left * 0.35))) : 0.0;
float3 aura = Wing.y * (float3(0.010, 0.034, 0.070) * pow(rim, 2.6) + float3(0.0005, 0.0016, 0.0034)) * (region > 0.5 && region < 1.5 ? 0.0 : 1.0);
aura += spark * (AmbSky.rgb * 2.2 + Wing.y * float3(0.03, 0.05, 0.07)) + (region > 0.5 && region < 1.5 ? T.Srgb(C) * Wing.y * 0.06 : 0.0);
return T.Srgb(C) * KG.y * State.w * 6.0 + aura + (region > 0.5 && region < 1.5 ? AmbSky.rgb * 0.06 : 0.0);
//! vertex
//! in U UV 0
//! in RM UV 1
//! in Move Inst3 0
//! in Bend Inst 3
//! param Swim vector 0,0,0,0 [prim 4]
//! param Beat vector 0,0,0,0 [prim 8]
//! param Wing vector 0,0,0,0 [prim 12]
#include "animal.hlsl"
// Move (per instance) or Swim (one of a kind): phase, wing angle, strength of the wave. Bend: sideways (fish) 1, up and down (whales) 0
float3 fw = normalize(TransformLocalVectorToWorld(Parameters, float3(1, 0, 0))), rt = normalize(TransformLocalVectorToWorld(Parameters, float3(0, 1, 0))), up = normalize(TransformLocalVectorToWorld(Parameters, float3(0, 0, 1)));
float phase = Move.x + Swim.x, wing = Move.y + Swim.y, power = Move.z + Swim.z;
float3 o = 0;
float along = U.x, out_ = U.y;
if (abs(out_) > 0.001)
{
	float a = wing + sin(phase) * Beat.x, b = sin(phase - 1.1) * Beat.y - wing * 0.55;
	o += An.Flap(out_, a, b, Wing.x > 0.0 ? Wing.x : 1.4, up, rt);
}
float tail = saturate(Beat.z > 0.0 ? (Beat.w - along) * Beat.z : 0.0);
float wave = sin(phase + along * Swim.w) * tail * tail * power * 100.0;
o += (Bend + 0.0 > 0.5 ? rt : up) * wave;
return o;
