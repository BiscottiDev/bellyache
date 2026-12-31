//! model Water
//! flags worldnormal twosided
//! in WP WorldNoOffset
//! in Side Side
//! in Tm Time
//! param SeaM texture /Game/Tip/Tex/T_sea_m mask
//! param Rip texture /Engine/EngineResources/Black.Black mask
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Light texture /Engine/EngineResources/DefaultVolumeTexture.DefaultVolumeTexture volume
//! param W0 vector 0.92,0.39,0.3696,0.105
//! param W1 vector -0.45,0.89,0.5712,0.075
//! param W2 vector 0.62,-0.78,0.9973,0.045
//! param W3 vector -0.96,-0.28,1.8480,0.022
//! param Phase vector 0,0,0,0
//! param Ship vector 14,0,3.4,9.5
//! global Berg Weather SunDir SunCol AmbSky
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Nrm float3 Normal
//! out Foam float Opacity
//! out Sca float3 Scatter
//! out Abs float3 Absorb
//! out Pha float Phase
#include "common.hlsl"
// W: direction, 2 pi / length, height with swell. Rip: r height of the small rings around things (0.5 = calm), g foam; covers 108 m
// around the berg. Weather.z: wind
float3 P = WSDemote(WP) * 0.01;
float3 toCam = ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative;
float dist = length(toCam) * 0.01, up = toCam.z * 0.01 / max(dist, 0.01);
float wind = saturate(Weather.z * 0.2 - 0.25);                        // calm weather has about 1.3
float2 p = P.xy;
float fade = smoothstep(190.0, 40.0, dist);
float4 ks[4] = { W0, W1, W2, W3 };
float2 g = 0.0;
float h = 0.0;
for (int i = 0; i < 4; ++i)
{
	float f = dot(p, ks[i].xy) * ks[i].z + Phase[i];
	h += ks[i].w * sin(f);
	g += ks[i].xy * ks[i].w * ks[i].z * cos(f);
}
g *= lerp(0.6, 1.0, fade);
// small waves: the same picture in three sizes, sliding over each other
float2x2 turn = float2x2(0.80, 0.60, -0.60, 0.80);
float2 q = mul(turn, p);
float4 a = SeaM.Sample(SeaMSampler, p / 14.0 + float2(-0.055, 0.012) * Tm), b = SeaM.Sample(SeaMSampler, q / 5.3 + float2(-0.12, 0.05) * Tm), c = SeaM.Sample(SeaMSampler, q.yx / 47.0 + float2(0.010, -0.022) * Tm);
float calm = Noise3.SampleLevel(Noise3Sampler, float3(p / 210.0, Tm * 0.004), 0).b;     // gusts leave darker and lighter patches
float chop = lerp(0.55, 1.35, smoothstep(0.25, 0.75, calm)) * (1.0 + wind * 0.8);
g += (a.rg - 0.5) * 0.30 * chop + mul(b.rg - 0.5, turn) * 0.20 * chop * smoothstep(120.0, 20.0, dist) + (c.gr - 0.5) * 0.22 * chop;
float rip = 0.0;
float2 ru = p / 108.0 + 0.5;
if (all(abs(ru - 0.5) < 0.495))
{
	float e = 1.0 / 384.0;
	float4 r0 = Rip.SampleLevel(RipSampler, ru, 0);
	float rx = Rip.SampleLevel(RipSampler, ru + float2(e, 0), 0).r - Rip.SampleLevel(RipSampler, ru - float2(e, 0), 0).r, ry = Rip.SampleLevel(RipSampler, ru + float2(0, e), 0).r - Rip.SampleLevel(RipSampler, ru - float2(0, e), 0).r;
	g += clamp(float2(rx, ry) * 7.0, -1.2, 1.2);                     // (4 m in 0..1) / 0.56 m
	rip = r0.g;
}
// how close is the ice, how close is the ship
float3 L = P - Berg.xyz * 0.01;
float ice = 0.0, milk = 0.0;
if (Berg.a > 0.5)
{
	float3 uvw = float3((-Berg.z * 0.01 + 0.55) / 112.0, L.x / 64.0, L.y / 64.0);      // half a metre up: only what sticks out of the water makes foam
	if (all(abs(uvw.yz - 0.5) < 0.499))
	{
		ice = Light.SampleLevel(LightSampler, uvw, 0).r;
		float around = 0.0;
		for (int k = 0; k < 5; ++k) around = max(around, Light.SampleLevel(LightSampler, uvw + float3(0.0, sin(k * 1.2566 + 0.4), cos(k * 1.2566 + 0.4)) * (1.0 / 64.0), 0).r);
		ice = max(ice, around * 0.34);
	}
	milk = exp(-max(length(p) - 12.0, 0.0) / 16.0);
}
float2 s = abs(p - Ship.xy);
float along = saturate(s.y / Ship.w), wide = Ship.z * sqrt(saturate(1.0 - along * along * along * 0.92));
float hull = Ship.z > 0.0 ? 1.0 - smoothstep(0.0, 0.95, length(max(s - float2(wide, Ship.w), 0.0)) + 0.25 * (1.0 - a.b)) : 0.0;

// ---- foam: a bright broken line where the water touches, lace further out, white caps in a storm
float breathe = 0.5 + 0.5 * sin(Tm * 0.8 + a.b * 7.0);
float2 fp = p + g * 0.8;
float lace = SeaM.Sample(SeaMSampler, fp / 7.3 + float2(-0.006, 0.004) * Tm).a * 0.8 + SeaM.Sample(SeaMSampler, fp / 2.9 + 0.31).a * 0.45;
float zone = max(smoothstep(0.08, 0.60, ice + (b.b - 0.5) * 0.20 + breathe * 0.05), hull * 0.75);
float cover = zone * 0.92 + rip * 0.75;
float caps = wind * smoothstep(0.35, 0.95, h / max(W0.w + W1.w, 0.05) * 0.5 + 0.5 + (a.b - 0.5) * 1.2) * smoothstep(0.35, 0.7, calm);
cover = max(cover, caps * 0.9);
float foam = saturate(smoothstep(1.02 - cover, 1.45 - cover * 0.95, lace + (a.b - 0.5) * 0.25) + smoothstep(0.72, 1.15, cover + (b.b - 0.5) * 0.5) * 0.85);
foam *= smoothstep(260.0, 60.0, dist);
Foam = foam * 0.94;
Base = float3(0.80, 0.88, 0.92) * (0.80 + 0.25 * b.b);
Rough = lerp(lerp(0.045, 0.20, smoothstep(10.0, 700.0, dist)) + wind * 0.05, 0.75, foam);
Spec = 0.255;
// far away the slopes average out
g *= lerp(1.0, 0.45, smoothstep(60.0, 900.0, dist));
Nrm = normalize(float3(-g, 1.0)) * (Side < 0.0 ? -1.0 : 1.0);
// air bubbles and ice dust around the berg make the water milky and turquoise
Abs = float3(0.0032, 0.00066, 0.00042);
Sca = float3(0.000045, 0.00012, 0.00019) + float3(0.00012, 0.00046, 0.00050) * milk + float3(0.0010, 0.0016, 0.0016) * (rip * 0.6 + zone * 0.35);
Pha = 0.35;
if (Side < 0.0)
{
	// from below: a round window to the sky, and all around it a mirror of the deep
	float3 V = normalize(toCam), n = normalize(float3(-g * 1.25, 1.0));
	float c1 = saturate(-dot(n, V)), s2 = 1.777 * (1.0 - c1 * c1), R = 1.0;
	float3 outside = 0.0;
	if (s2 < 1.0)
	{
		float c2 = sqrt(1.0 - s2), rs = (1.333 * c1 - c2) / (1.333 * c1 + c2), rp = (c1 - 1.333 * c2) / (c1 + 1.333 * c2);
		R = saturate(0.5 * (rs * rs + rp * rp));
		float3 o = normalize(refract(-V, -n, 1.333));
		float sd = saturate(dot(o, SunDir.xyz));
		outside = AmbSky.rgb * lerp(2.1, 1.15, saturate(o.z)) + SunCol.rgb * (pow(sd, 700.0) * 46.0 + pow(sd, 36.0) * 1.1 + 0.10);
	}
	float3 mirror = float3(0.018, 0.17, 0.23) * (AmbSky.rgb * 1.25 + SunCol.rgb * 0.40) * (0.75 + 0.5 * b.b);
	Base = 0.0; Rough = 1.0; Spec = 0.0; Foam = 1.0;
	Nrm = float3(0.0, 0.0, -1.0);
	Sca = 0.0;
	return lerp(outside, mirror, R) * (1.0 - foam * 0.55) + foam * (AmbSky.rgb * 0.5 + SunCol.rgb * 0.16);
}
return 0.0;
//! vertex
//! in WP WorldNoOffset
//! in Cam Camera
//! param Rip texture /Engine/EngineResources/Black.Black mask
//! param W0 vector 0.92,0.39,0.3696,0.105
//! param W1 vector -0.45,0.89,0.5712,0.075
//! param W2 vector 0.62,-0.78,0.9973,0.045
//! param W3 vector -0.96,-0.28,1.8480,0.022
//! param Phase vector 0,0,0,0
float3 P = WSDemote(WP) * 0.01, C = WSDemote(Cam) * 0.01;
float r = distance(P.xy, C.xy);
float4 ks[4] = { W0, W1, W2, W3 };
float h = 0.0;
for (int i = 0; i < 4; ++i) h += ks[i].w * sin(dot(P.xy, ks[i].xy) * ks[i].z + Phase[i]);
h *= smoothstep(190.0, 40.0, r);
float2 ru = P.xy / 108.0 + 0.5;
if (r < 60.0 && all(abs(ru - 0.5) < 0.495)) h += clamp((Rip.SampleLevel(RipSampler, ru, 0).r - 0.5) * 4.0, -0.5, 0.5) * 0.55;
return float3(0.0, 0.0, h * 100.0);
