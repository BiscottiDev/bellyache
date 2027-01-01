//! model Unlit
//! blend Premultiplied
//! flags twosided worldnormal
//! in Q UV 0
//! in KA UV 1
//! in ZW UV 2
//! in WP World
//! in SD SceneDepth
//! in PD PixelDepth
//! param Box vector 30,30,20,0.03
//! param Cam vector 0,0,0,0
//! param Kind vector 0,1,1.7,0
//! param Light texture /Engine/EngineResources/DefaultVolumeTexture.DefaultVolumeTexture volume
//! global SunDir SunCol AmbSky Berg
//! out Op float Opacity
#include "common.hlsl"
#include "flakes.hlsl"
// Kind: x what (0 snow 1 embers 2 petals 3 fireflies 4 glitter 5 far snow 6 bubbles 7 ash), y how strong, z from how near on (m), w share of the cards; Cam.a the clock
float4 R = float4(KA, ZW);
float3 P = WSDemote(WP) * 0.01, rel = P - Cam.xyz;
float far = length(rel), r = length(Q), a = Fl.Fade(rel, Box.xyz, Kind.z) * Kind.y, t = Cam.a;
float real = Box.a * (0.55 + R.w * 0.9);
a *= pow(saturate(real / max(real, far * Fl.Pixel(ResolvedView.ViewToClip[1][1], ResolvedView.ViewSizeAndInvSize.y) * 1.3)), 2.0);
a *= saturate((SD - PD) / 12.0);
if (Berg.a > 0.5)
{
	float3 L = (WSDemote(WP) - Berg.xyz) / float3(6400.0, 6400.0, 11200.0);
	if (all(L > 0.0) && all(L < 1.0)) a *= smoothstep(0.25, 0.6, Light.SampleLevel(LightSampler, L.zxy, 0).b);
}
int kind = (int)(Kind.x + 0.5);
float3 V = rel / max(far, 1e-3), sun = SunCol.rgb * 2.3, sky = AmbSky.rgb * 1.25, c = 0.0;
float toSun = pow(saturate(dot(V, SunDir.xyz)), 8.0);
Op = 0.0;
if (r > 1.0 || a <= 0.002) return 0.0;
if (kind == 6)
{
	// a bubble: a thin rim, and in it a small window with the sky
	float rim = smoothstep(0.60, 0.93, r) * smoothstep(1.0, 0.93, r), hl = smoothstep(0.24, 0.10, length(Q - float2(-0.36, 0.42))) + 0.35 * smoothstep(0.30, 0.12, length(Q - float2(0.34, -0.40)));
	c = (sky * 1.5 + sun * 0.5) * (rim * 0.55 + hl * 0.9 + 0.03) * a;
	Op = a * (0.04 + 0.12 * rim);
}
else if (kind == 7)
{
	// burnt paper, as thin as nothing. Some of it still glows at the edge
	float edge = 1.0 - 0.30 * sin(atan2(Q.y, Q.x) * (2.0 + floor(R.x * 4.0)) + R.y * 40.0);
	a *= smoothstep(edge, edge * 0.55, r) * 0.85;
	c = float3(0.10, 0.092, 0.090) * (sky * 1.3 + sun * 0.5 + 0.02) * a + float3(1.0, 0.20, 0.02) * a * step(0.86, R.z) * smoothstep(0.35, 0.8, r) * (0.6 + 0.4 * sin(t * 5.0 + R.y * 30.0));
	Op = a;
}
else if (kind == 0 || kind == 5)
{
	// a clump of crystals: uneven at the edge, brighter where the sun shines through
	float edge = 1.0 - 0.16 * sin(atan2(Q.y, Q.x) * (3.0 + floor(R.x * 4.0)) + R.y * 40.0);
	a *= smoothstep(edge, edge * (kind == 5 ? 0.05 : 0.42), r) * (kind == 5 ? 0.55 : 0.92);
	c = (sky * 0.92 + sun * (0.17 + 0.55 * toSun)) * a;
	Op = a;
}
else if (kind == 1)
{
	float g = 1.0 - r, f = 0.55 + 0.45 * sin(t * (3.0 + R.x * 6.0) + R.y * 50.0);
	c = lerp(float3(3.4, 0.62, 0.08), float3(4.4, 1.8, 0.4), R.z) * g * g * f * a * 1.7;
}
else if (kind == 2)
{
	// petals of ice blossom, thin enough for the light to come through
	float2 q = Q * float2(1.0, 1.25);
	float leaf = smoothstep(1.0, 0.86, length(q)) * smoothstep(-0.05, 0.25, 1.0 - length(q - float2(0.0, 1.05)) * 1.6 + 0.5);
	float3 tone = R.y < 0.45 ? float3(1.0, 0.62, 0.74) : R.y < 0.8 ? float3(1.0, 0.86, 0.90) : float3(1.0, 0.74, 0.55);
	a *= leaf;
	c = tone * (sky * 0.75 + sun * (0.22 + 0.5 * toSun)) * (0.72 + 0.28 * Q.y) * a;
	Op = a;
}
else if (kind == 3)
{
	float g = 1.0 - r;
	c = lerp(float3(0.62, 1.0, 0.42), float3(0.35, 1.0, 0.85), R.z) * (g * g * 0.8 + pow(g, 8.0) * 3.0) * (0.45 + 0.55 * sin(t * (0.6 + R.x) + R.y * 50.0)) * a * 1.5;
}
else
{
	// diamond dust: hardly ever there, and then very bright
	float tw = pow(max(0.0, sin(t * (1.2 + R.x * 2.4) + R.y * 90.0)), 26.0), s = 1.0 - r;
	float2 q = abs(Q);
	s = s * s * 0.8 + smoothstep(0.13, 0.0, q.x * q.y * 9.0) * s;
	c = (float3(1.0, 0.97, 0.88) * sun * (0.22 + 0.9 * toSun) + sky * 0.25 + float3(0.02, 0.03, 0.05)) * s * tw * a * 2.4;
}
return c;
//! vertex
//! in Q UV 0
//! in KA UV 1
//! in ZW UV 2
//! in L Local
//! param Box vector 30,30,20,0.03
//! param Cam vector 0,0,0,0
//! param Kind vector 0,1,1.7,0
//! param Drift vector 0,0,0,1
//! param Vel vector 0,0,0,0
//! param Light texture /Engine/EngineResources/DefaultVolumeTexture.DefaultVolumeTexture volume
//! global Berg
#include "flakes.hlsl"
// Drift: metres the air has travelled, a: how much they sway. Vel: how they move past the eye (m/s), a: the height below which there are none
float4 R = float4(KA, ZW);
float3 rel = Fl.Place(R, Drift.xyz, Box, Cam.xyz, Cam.a, Drift.a), P = Cam.xyz + rel;
float far = max(length(rel), 1e-3), show = Fl.Fade(rel, Box.xyz, Kind.z);
if (frac(R.x * 7.13 + R.w * 3.71 + R.y * 1.37) > Kind.w || P.z < Vel.a - 0.05) show = 0.0;
if (Berg.a > 0.5)
{
	float3 U = (P * 100.0 - Berg.xyz) / float3(6400.0, 6400.0, 11200.0);
	if (all(U > 0.0) && all(U < 1.0) && Light.SampleLevel(LightSampler, U.zxy, 0).b < 0.25) show = 0.0;
}
if (show <= 0.003) return float3(0.0, 0.0, -900000.0);
float3 to = rel / far, v = Vel.xyz, dir = v - to * dot(v, to);
float sp = length(dir), size = max(Box.a * (0.55 + R.w * 0.9), far * Fl.Pixel(ResolvedView.ViewToClip[1][1], ResolvedView.ViewSizeAndInvSize.y) * 1.3);
float3 up = ResolvedView.ViewUp, d = sp > 0.05 ? dir / sp : up;
float turn = 1.0;
int kind = (int)(Kind.x + 0.5);
if (kind == 4) size = min(size, far * 0.011);      // a glint is a point of light, also right in front of the eye
if (kind == 2)
{
	float a = Cam.a * (1.5 + R.x * 3.0) + R.y * 40.0;
	float3 r = normalize(cross(float3(0.0, 0.0, 1.0), to) + float3(1e-4, 0.0, 0.0)), u = cross(to, r);
	d = r * cos(a) + u * sin(a);
	sp = 0.0;
	turn = abs(cos(Cam.a * (2.0 + R.z * 4.0) + R.x * 30.0)) * 0.7 + 0.18;
}
float3 side = normalize(cross(d, to) + float3(1e-5, 0.0, 0.0));
return (rel + side * Q.x * size * turn + d * Q.y * size * (1.0 + min(sp * 0.16, 9.0))) * 100.0 - L;
