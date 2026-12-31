//! model Unlit
//! blend Premultiplied
//! flags twosided worldnormal
//! in WP World
//! in Q UV 0
//! in KA UV 1
//! in ST UV 2
//! in ZH UV 3
//! in C Colour
//! in CA ColourAlpha
//! in Xw VertexNormal
//! in SD SceneDepth
//! in PD PixelDepth
//! in Sc SceneColour
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global SunDir SunCol AmbSky AmbGround
//! out Op float Opacity
#include "common.hlsl"
// Q -1..1; KA kind, age; ST seed, share of life; ZH size in cm, brightness. Kinds as in ETipBit
struct FSprite
{
	float3 Fire(float t) { return float3(1.0, 0.36, 0.05) * smoothstep(0.0, 0.35, t) + float3(0.5, 0.75, 0.25) * smoothstep(0.35, 0.8, t) + float3(0.1, 0.4, 0.9) * smoothstep(0.8, 1.2, t); }
};
FSprite S;
int kind = (int)(KA.x + 0.5);
float age = KA.y, seed = ST.x, share = ST.y, r = length(Q), a = CA;
float3 col = C * ZH.y, V = normalize(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative);
float3 sun = SunCol.rgb * 2.3, sky = AmbSky.rgb * 1.25;
float soft = saturate((SD - PD) / clamp(ZH.x * 0.6, 4.0, 60.0)), near = smoothstep(12.0, 70.0, PD);
if (r > 1.0) { Op = 0.0; return 0.0; }
if (kind == 0 || kind == 7)
{
	// steam: lumps that are eaten away while they grow
	float3 p = float3(Q * 0.16 + seed * 1.7, seed + age * 0.10);
	float n = Noise3.SampleLevel(Noise3Sampler, p, 0).r * 0.62 + Noise3.SampleLevel(Noise3Sampler, p * 2.7 + 0.31, 0).r * 0.38;
	float dens = smoothstep(0.16 + share * 0.34, 0.92 + share * 0.2, (1.0 - r) * 1.15 + (n - 0.52) * 1.9);
	float3 X = ResolvedView.ViewRight, Y = ResolvedView.ViewUp;
	float3 N = normalize(X * (Q.x + (n - 0.5) * 0.7) + Y * (Q.y + (n - 0.5) * 0.7) + V * sqrt(saturate(1.0 - r * r)));
	float l = saturate(dot(N, SunDir.xyz) * 0.55 + 0.45), back = pow(saturate(dot(-V, SunDir.xyz)), 7.0) * (1.0 - dens * 0.7);
	col *= sun * (0.20 + 0.48 * l * l + back * 0.9) + lerp(AmbGround.rgb, sky, saturate(N.z * 0.5 + 0.5)) * 0.95;
	a *= dens * soft * near;
	Op = a;
	return col * a;
}
if (kind == 1)
{
	// water: a small lens. The world stands on its head in it, its edge mirrors the sky
	float rim = pow(r, 5.0), hl = smoothstep(0.34, 0.14, length(Q - float2(-0.30, 0.42)));
	float2 size = ZH.x * float2(ResolvedView.ViewToClip[0][0], ResolvedView.ViewToClip[1][1]) * 0.5 / max(PD, 1.0);
	float2 uv = clamp(ScreenAlignedPosition(GetScreenPosition(Parameters)) + Q * float2(-1.0, 1.0) * size * (3.0 + 5.0 * r * r), 0.002, 0.998);
	float3 behind = DecodeSceneColorAndAlpharForMaterialNode(uv).rgb;
	col = lerp(behind * lerp(1.0, C * 1.35, 0.30), sky * 1.1 + sun * 0.12, rim * 0.55) + hl * (sky * 1.1 + sun * 0.9);
	a *= smoothstep(1.0, 0.84, r) * saturate(soft * 3.0);
	Op = saturate(a);
	return col * a;
}
if (kind == 2)
{
	float g = 1.0 - r;
	Op = 0.0;
	return col * (g * g * 0.55 + pow(g, 7.0) * 2.4) * a * soft * smoothstep(5.0, 40.0, PD);
}
if (kind == 3)
{
	// a glint: a point with four thin rays
	float2 q = abs(Q);
	float g = pow(1.0 - r, 5.0) * 1.6 + (smoothstep(0.045, 0.0, q.x) * pow(1.0 - q.y, 3.0) + smoothstep(0.045, 0.0, q.y) * pow(1.0 - q.x, 3.0)) * 0.9;
	Op = 0.0;
	return col * g * a * soft * (0.65 + 0.35 * sin(age * 23.0 + seed * 9.0));
}
if (kind == 4)
{
	a *= smoothstep(45.0, 150.0, PD - ZH.x);              // never a wall of glass in front of the eyes
	float rim = smoothstep(0.62, 0.95, r) * smoothstep(1.0, 0.95, r), hl = smoothstep(0.22, 0.10, length(Q - float2(-0.42, 0.45)));
	a *= 0.05 + rim * 0.55 + hl * 0.9;
	Op = saturate(a) * 0.6;
	return col * (sky * 1.1 + sun * 0.25) * a;
}
if (kind == 5)
{
	float3 p = float3(Q * 0.20 + seed * 1.3, seed - age * 0.55);
	float n = Noise3.SampleLevel(Noise3Sampler, p, 0).r * 0.6 + Noise3.SampleLevel(Noise3Sampler, p * 2.4 + 0.2, 0).r * 0.4;
	float d = (1.0 - r) * 1.25 + (n - 0.55) * 1.5 - share * 0.85, body = smoothstep(0.0, 0.5, d);
	float hot = saturate(d * 1.1 + 0.25 - share * 0.5);
	float blue = saturate(C.b * 2.0 - C.r * 2.0);
	float3 f = lerp(S.Fire(hot) * ZH.y, col * (0.5 + hot * 1.4), blue);
	a *= body * soft * near;
	Op = a * 0.35 * (1.0 - blue);
	return f * a * 1.5;
}
if (kind == 10)
{
	// paper: a small card that tumbles, and flashes when the light hits it
	float w = age * (6.0 + 6.0 * frac(seed * 7.31)) + seed * 20.0, tip = cos(w), turn = seed * 40.0 + age * (frac(seed * 3.7) - 0.5) * 5.0;
	float2 q = float2(Q.x * cos(turn) - Q.y * sin(turn), Q.x * sin(turn) + Q.y * cos(turn));
	float e = max(abs(q.x) / 0.78, abs(q.y) / max(0.50 * abs(tip), 0.05));
	a *= smoothstep(1.0, 0.85, e) * near;
	Op = a;
	return (col * (max(sky * 0.85, 0.16) + sun * (0.22 + 0.55 * saturate(tip * 0.5 + 0.5))) + pow(saturate(sin(w + 0.6)), 24.0) * sun * 0.5) * a;
}
if (kind == 6)
{
	// snow and dust
	float g = smoothstep(1.0, 0.2, r);
	a *= g * near;
	Op = a;
	return col * (sky * 0.9 + sun * 0.35) * a;
}
Op = 0.0;
return 0.0;
