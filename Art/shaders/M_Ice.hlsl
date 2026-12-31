//! model Subsurface
//! flags worldnormal
//! in WP World
//! in N VertexNormal
//! in Lc Local
//! in A Colour
//! in Ridge ColourAlpha
//! in Tm Time
//! param Light texture /Engine/EngineResources/DefaultVolumeTexture.DefaultVolumeTexture volume
//! param Wet texture /Engine/EngineResources/DefaultVolumeTexture.DefaultVolumeTexture volume
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param IceN texture /Game/Tip/Tex/T_ice_n mask
//! param IceM texture /Game/Tip/Tex/T_ice_m mask
//! param Chip texture /Game/Tip/Tex/T_ice_chip_m mask
//! param SnowN texture /Game/Tip/Tex/T_snow_n mask
//! param SnowM texture /Game/Tip/Tex/T_snow_m mask
//! param Lit0 vector 0.68,0.89,1.0,0
//! param Lit1 vector 0.16,0.63,0.96,0
//! param Lit2 vector 0.08,0.79,0.42,0
//! param Lit3 vector 0.47,0.33,0.96,0
//! param Lit4 vector 1.0,0.35,0.44,0
//! param Lit5 vector 0.07,0.13,0.89,0
//! param Deep0 vector 0.004,0.31,0.72,0
//! param Deep1 vector 0.002,0.14,0.55,11
//! param Deep2 vector 0.002,0.20,0.12,25
//! param Deep3 vector 0.06,0.014,0.35,41
//! param Deep4 vector 0.35,0.008,0.06,59
//! param Deep5 vector 0.003,0.004,0.06,77
//! param Kind vector 0,0,0,0 [prim 0]
//! param Sonar vector 0,0,0,0
//! param Look vector 5.0,1,0,0
//! param Glow0 vector 0,0,0,0
//! param Hue0 vector 0,0,0,0
//! param Glow1 vector 0,0,0,0
//! param Hue1 vector 0,0,0,0
//! param Glow2 vector 0,0,0,0
//! param Hue2 vector 0,0,0,0
//! param Glow3 vector 0,0,0,0
//! param Hue3 vector 0,0,0,0
//! param Glow4 vector 0,0,0,0
//! param Hue4 vector 0,0,0,0
//! param Glow5 vector 0,0,0,0
//! param Hue5 vector 0,0,0,0
//! param Glow6 vector 0,0,0,0
//! param Hue6 vector 0,0,0,0
//! param Glow7 vector 0,0,0,0
//! param Hue7 vector 0,0,0,0
//! param Frozen texture /Engine/EngineResources/Black.Black mask
//! global SunDir SunCol AmbSky AmbGround Weather Heart
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
//! out Under float3 Subsurface
//! out Thick float Opacity
#include "common.hlsl"
// Everything in metres of the berg, z up. A: openness, thin ice, depth below the old surface (/12). Kind.x: 1 = a loose piece
// (no longer in the volumes), yzw: where its middle was
struct FIce
{
	FTip T;
	float4 Cell(Texture3D V, SamplerState S, float3 p) { return V.SampleLevel(S, float3(p.z / 112.0, p.x / 64.0, p.y / 64.0), 0); }
	float3 Through(float3 thick, float3 thin, float metres) { return exp(lerp(thick, thin, exp(-metres * 0.17))); }
	float4 Tri(Texture2D X, SamplerState S, float3 p, float3 w) { return X.Sample(S, p.yz) * w.x + X.Sample(S, p.xz) * w.y + X.Sample(S, p.xy) * w.z; }
	// one of the three sides by chance; the picture is averaged over the frames anyway
	float4 One(Texture2D X, SamplerState S, float3 p, float3 dx, float3 dy, float3 w, float r)
	{
		if (r < w.x) return X.SampleGrad(S, p.yz, dx.yz, dy.yz);
		if (r < w.x + w.y) return X.SampleGrad(S, p.xz, dx.xz, dy.xz);
		return X.SampleGrad(S, p.xy, dx.xy, dy.xy);
	}
	// tiny mirrors that flash as you move
	float Glint(float3 p, float3 h, float scale, float sharp)
	{
		float3 q = p * scale, r = T.Hash3(floor(q));
		return pow(abs(dot(normalize(r * 2.0 - 1.0), h)), sharp) * smoothstep(0.5, 0.15, length(frac(q) - 0.5 - (r - 0.5) * 0.5));
	}
};
FIce I;
float3 P = WSDemote(WP) * 0.01;
bool loose = Kind.x > 0.5;
float3 L = Lc * 0.01 + Kind.yzw * Kind.x;
float3 toCam = ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative;
float dist = length(toCam) * 0.01;
float3 V = normalize(toCam);
float3 fN = normalize(cross(ddy(Parameters.WorldPosition_CamRelative), ddx(Parameters.WorldPosition_CamRelative)));
if (dot(fN, V) < 0.0) fN = -fN;
float3 sN = normalize(N);
float open = A.r, thin = A.g, bury = A.b * 12.0, edge = Ridge * 2.0 - 1.0;
float dither = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8), dither2 = frac(dither * 7.13 + 0.37);
float4 n1 = Noise3.SampleLevel(Noise3Sampler, L * 0.043, 0), n2 = Noise3.SampleLevel(Noise3Sampler, L * 0.17, 0);

// ---- which ice is this
float depth = 107.0 - L.z, wob = (n1.r - 0.5) * 9.0 + (n2.r - 0.5) * 1.6, d = depth + wob;
float4 lits[6] = { Lit0, Lit1, Lit2, Lit3, Lit4, Lit5 }, deeps[6] = { Deep0, Deep1, Deep2, Deep3, Deep4, Deep5 };
float3 lit = lits[0].rgb, deep = deeps[0].rgb;
float emit = lits[0].a;
for (int i = 1; i < 6; ++i)
{
	float k = smoothstep(deeps[i].a - 1.9, deeps[i].a + 1.9, d);
	lit = lerp(lit, lits[i].rgb, k); deep = lerp(deep, deeps[i].rgb, k); emit = lerp(emit, lits[i].a, k);
}
float star = smoothstep(Deep5.a - 1.0, Deep5.a + 2.0, d), rose = smoothstep(Deep4.a - 1.0, Deep4.a + 2.0, d) * (1.0 - star);
float inner = 1.0 - exp(-bury * 0.55);                          // 0: weathered skin, 1: freshly exposed core
float4 here = I.Cell(Light, LightSampler, L + sN * 0.6);
float2 melt = I.Cell(Wet, WetSampler, L).rg;
if (loose) { here = float4(0.0, 0.0, 1.0, 1.0); melt = float2(0.35, 0.0); }
float wet = saturate(melt.x * 1.3) * saturate(inner * 6.0 + 0.25), hot = melt.y;
float sky = here.b;

// ---- shape: chiselled outside, melted smooth and dimpled inside
float near = smoothstep(75.0, 14.0, dist);
float3 N0 = normalize(lerp(sN, fN, lerp(0.42, 0.12, saturate(inner * 1.25)) * (1.0 - wet * 0.7)));
float3 w3 = pow(abs(sN), 5.0);
w3 /= w3.x + w3.y + w3.z;
float3 pL = L * 0.30, dx = ddx(L), dy = ddy(L);
float4 an = float4(IceN.Sample(IceNSampler, pL.yz).rg - 0.5, IceN.Sample(IceNSampler, pL.xz).rg - 0.5), cn = float4(IceN.Sample(IceNSampler, pL.xy).rg - 0.5, 0, 0);
float hgt = I.Tri(IceM, IceMSampler, pL * 0.85, w3).b;
float3 pt = float3(0, an.xy) * w3.x + float3(an.z, 0, an.w) * w3.y + float3(cn.xy, 0) * w3.z;
float graze = smoothstep(0.02, 0.45, abs(dot(N0, V)));          // ripples seen edge-on turn into noise
// the weathered outside is broken into flat little faces
float3 cL = L * 0.21;
float4 ca = Chip.Sample(ChipSampler, cL.yz), cb = Chip.Sample(ChipSampler, cL.xz + 0.37), cc = Chip.Sample(ChipSampler, cL.xy + 0.71);
float3 chip = float3(0, ca.xy - 0.5) * w3.x + float3(cb.x - 0.5, 0, cb.y - 0.5) * w3.y + float3(cc.xy - 0.5, 0) * w3.z;
float chipH = ca.z * w3.x + cb.z * w3.y + cc.z * w3.z, chipE = ca.w * w3.x + cb.w * w3.y + cc.w * w3.z;
if (loose) { pt = TransformLocalVectorToWorld(Parameters, pt); chip = TransformLocalVectorToWorld(Parameters, chip); }
float rough0 = (1.0 - smoothstep(0.1, 0.75, inner)) * (1.0 - wet);
N0 = normalize(N0 - chip * 1.9 * rough0 * smoothstep(130.0, 30.0, dist));
float3 Nn = normalize(N0 + pt * 2.6 * near * lerp(0.18, 0.80, inner) * (1.0 - wet * 0.3) * (0.25 + 0.75 * graze));
if (wet > 0.02)
{
	// a film of water running down
	float3 q = L * float3(1.0, 1.0, 0.55) + float3(0.0, 0.0, Tm * 0.42);
	float2 e = IceN.Sample(IceNSampler, q.yz * 0.9).rg - 0.5, f = IceN.Sample(IceNSampler, q.xz * 0.9).rg - 0.5;
	Nn = normalize(Nn + (float3(0, e) * w3.x + float3(f.x, 0, f.y) * w3.y) * wet * near * 0.9);
}

float frostGuess = lerp(0.6, 0.15, inner) * (1.0 - wet * 0.6);
// ---- light on its way through the ice: from the eye in, and from there out to the sun and the sky
float3 sunC = SunCol.rgb * 2.3, skyC = AmbSky.rgb * 1.25;
float band = frac(d / 16.0);                                    // each layer deepens towards its base
lit = lerp(lit, lerp(lit, deep, 0.26), smoothstep(0.1, 1.0, band) * step(Deep1.a, d));
float3 L0 = log(max(lit, 0.012)), L1 = log(max(deep, 0.004));
float3 rd = refract(-V, normalize(lerp(Nn, sN, 0.55 * rough0)), 0.76);      // the broken skin must not break up the depth behind it
float phase = 0.30 + 0.70 * pow(saturate(dot(-V, SunDir.xyz) * 0.5 + 0.5), 2.2);
float3 in0 = 0.0;
float metres = 0.0;
if (loose)
{
	metres = lerp(6.0, 0.9, thin);
	in0 = I.Through(L1, L0, metres * 1.5) * (sunC * phase * 0.45 * exp(-metres * 0.12) + skyC * 0.55);
}
else
{
	const int Steps = Weather.y > 0.75 ? 3 : Weather.y > 0.25 ? 4 : 6;      // Weather.y: how much the picture has to save
	float t = 0.0;
	for (int s = 0; s < Steps; ++s)
	{
		float t0 = t;
		t = -log(1.0 - (s + dither) / Steps * 0.95) / 0.27;
		float4 c = I.Cell(Light, LightSampler, L + rd * t);
		float solid = saturate(c.r * 1.5 + exp(-t * 2.5));
		metres += solid * (t - t0);
		float toSun = c.g * c.g * 36.0;
		float3 from = sunC * phase * I.Through(L1, L0, metres + toSun) * exp(-toSun * 0.05) + skyC * (pow(c.a, 0.62) * 1.05 + 0.10) * I.Through(L1, L0, metres + 1.2 + (1.0 - c.a) * 6.0);
		// out on the other side: the sky seen through a thin wall
		float3 beyond = (skyC * (0.35 + 0.65 * saturate(rd.z + 0.4)) * c.b + sunC * pow(saturate(dot(rd, SunDir.xyz)), 24.0) * exp(-toSun)) * I.Through(L1, L0, metres);
		in0 += lerp(beyond, from, solid);
	}
	in0 /= Steps;
}
float3 body = I.Through(L1, L0, metres);

// ---- what is frozen in there: a picture of only those things, with their distance. The deeper, the more blurred and tinted
float clear = 0.0, ring = 0.0;
if (!loose && Look.y > 0.0)
{
	// the picture has the size of the window, but is only filled as far as the engine really renders
	uint fw, fh;
	Frozen.GetDimensions(fw, fh);
	float2 used = min(ResolvedView.ViewSizeAndInvSize.xy / float2(fw, fh), 1.0);
	float2 uv = GetViewportUV(Parameters), bent = mul(float4(Nn - sN * 0.55, 0.0), ResolvedView.TranslatedWorldToView).xy * float2(1.0, -1.0);
	float along = dist / max(Parameters.ScreenPosition.w * 0.01, 0.01), t0 = 1.6;
	float3 seen = 0.0;
	float4 f0 = Frozen.SampleLevel(FrozenSampler, uv * used, 0);
	if (Look.z > 0.5 && Look.z < 1.5) { Base = 0.0; Rough = 1.0; Spec = 0.0; Occ = 1.0; Nrm = sN; Under = 0.0; Thick = 1.0; return f0.a > 60000.0 || f0.a < 1.0 ? float3(0.2, 0.0, 0.2) : f0.rgb * 2.0; }
	if (f0.a > 1.0 && f0.a < 60000.0) t0 = clamp(f0.a * 0.01 * along - dist, 0.1, 14.0);
	float spread = t0 / (dist + t0), hits = 0.0, tone = 0.0;
	const int Looks = Weather.y > 0.75 ? 2 : 4;
	for (int k = 0; k < Looks; ++k)
	{
		float ang = (k + dither) * 2.399963, rad = sqrt((k + dither2) / Looks) * (0.0012 + 0.026 * saturate(t0 * 0.16) * (0.35 + frostGuess)) * spread;
		float4 f = Frozen.SampleLevel(FrozenSampler, clamp(uv + bent * 0.055 * spread + float2(cos(ang), sin(ang) * 1.78) * rad, 0.001, 0.999) * used, 0);
		float t = f.a * 0.01 * along - dist;
		if (f.a < 1.0 || f.a > 60000.0 || t < 0.0) continue;
		float w = exp(-max(t - 0.8, 0.0) / Look.x);
		float4 lc = I.Cell(Light, LightSampler, L - V * t);
		float toSun = lc.g * lc.g * 36.0;
		// near the skin it has its own colours, further in it takes on those of the ice
		float3 tint = exp(lerp(L0, L1, saturate(t * 0.10)) * saturate(t * 0.15 - 0.02));
		seen += f.rgb * (sunC * 0.60 * exp(-toSun * 0.12) + skyC * (1.15 + 1.05 * lc.a) + 0.07) * tint * w;
		clear += w; hits += 1.0 / Looks;
	}
	clear /= Looks;
	seen *= 4.0 / Looks;
	// a thin coat of air bubbles all around it
	ring = 4.0 * hits * (1.0 - hits) * saturate(clear * 1.6);
	if (Look.z > 1.5)
	{
		Base = 0.0; Rough = 1.0; Spec = 0.0; Occ = 1.0; Nrm = sN; Under = 0.0; Thick = 1.0;
		if (Look.z < 2.5) return clear;
		if (Look.z < 3.5) return seen * 0.3;
		if (Look.z < 4.5) return in0;
		return t0 * 0.1;
	}
	in0 = in0 * (1.0 - clear * 0.96) + seen * 0.25 * 1.55 + (lit * 0.7 + 0.3) * skyC * ring * 0.85;
}

// ---- lights in the ice: hearts of fire, frost cores, the spot somebody is melting
float3 inner0 = 0.0;
if (!loose && Glow0.w > 0.0)
{
	float4 gs[8] = { Glow0, Glow1, Glow2, Glow3, Glow4, Glow5, Glow6, Glow7 }, hs[8] = { Hue0, Hue1, Hue2, Hue3, Hue4, Hue5, Hue6, Hue7 };
	for (int g = 0; g < 8; ++g)
	{
		if (gs[g].w <= 0.0) break;
		float3 D = gs[g].xyz - L;
		float reach = gs[g].w * 1.6, d0 = dot(D, D);
		if (d0 > reach * reach * 2.0) continue;
		float tc = clamp(dot(D, rd), 0.0, 7.0);
		float3 off = D - rd * tc;
		float d2 = dot(off, off), fall = saturate(1.0 - d2 / (reach * reach));
		in0 += hs[g].rgb * I.Through(L1, L0, tc * 0.8 + sqrt(d2) * 0.5) * 0.42 / (0.12 + d2) * fall * fall * exp(-tc * 0.22);
		inner0 += hs[g].rgb * lit * 0.10 / (0.30 + d0) * saturate(1.0 - d0 / (reach * reach));
	}
}

// ---- cracks, bubbles, layers of old snow
float close = smoothstep(46.0, 12.0, dist) * inner;
float3 inside = 0.0;
if (close > 0.0 && Weather.y < 0.75)
{
	float3 a = I.One(IceM, IceMSampler, (L + rd * 0.22) * 0.23, dx * 0.23, dy * 0.23, w3, dither2).rgb;
	float3 b = I.One(IceM, IceMSampler, (L + rd * 0.80) * 0.17 + 0.3, dx * 0.17, dy * 0.17, w3, dither).rgb;
	float3 c = I.One(IceM, IceMSampler, (L + rd * 1.90) * 0.12 + 0.7, dx * 0.12, dy * 0.12, w3, dither2).rgb;
	float cr = a.r * 0.75 + b.r * 0.55 + c.r * 0.40, bub = a.g * 0.35 + b.g * 0.22;
	inside = (lit * 0.55 + 0.10) * (cr + bub) * (sunC * 0.16 * exp(-here.g * here.g * 4.0) + skyC * 0.42 * (0.25 + 0.75 * here.a)) * close;
	// healed fractures mirror the light
	float3 pl = normalize(T.Hash3(floor(L * 0.55 + rd * 0.9 + n2.rgb * 1.3)) * 2.0 - 1.0);
	inside += lit * pow(abs(dot(pl, normalize(SunDir.xyz + V))), 22.0) * close * sunC * 0.16 * exp(-here.g * here.g * 6.0);
}
float lines = smoothstep(0.10, 0.0, abs(frac(depth * 0.42 + n1.r * 1.6) - 0.5)) * (0.35 + 0.65 * n2.r);
in0 = lerp(in0, in0 * 1.15 + lit * skyC * 0.10 * here.a, lines * 0.45 * inner);

// ---- snow and frost
float up = N0.z + (n2.r - 0.5) * 0.45 + (hgt - 0.5) * 0.12, old = 1.0 - smoothstep(0.15, 0.9, bury), fall = Weather.x;
// snow lies where it is flat, and a little deeper in the hollows of the broken face
up = sN.z * 0.72 + N0.z * 0.28 + (n2.r - 0.5) * 0.30 + (0.5 - chipH) * 0.20 * old;
float snow = max(old * smoothstep(0.60, 0.69, up) * (1.0 - star * 0.6), fall > 0.01 ? min(1.0, fall * 1.12) * smoothstep(0.30 - fall * 0.52, 0.62 - fall * 0.24, up + (hgt - 0.5) * 0.3) * 0.97 * smoothstep(0.35, 0.65, sky) : 0.0);
snow *= 1.0 - wet * (1.0 - fall);
float frost = lerp(lerp(0.66, 0.34, saturate(-N0.z + 0.35)), 0.06 + 0.18 * smoothstep(0.45, 0.9, hgt), inner);
frost *= 1.0 - star * 0.62;
frost = saturate(frost + max(edge, 0.0) * 0.40 * (1.0 - wet) + (chipE * 0.20 + (chipH - 0.5) * 0.55) * rough0 * near - wet * 0.3);
frost *= 1.0 - saturate(clear * 1.5) * 0.90;
snow *= 1.0 - saturate(clear * 1.4) * 0.55;
float tile = Noise3.SampleLevel(Noise3Sampler, floor(L * 1.4 + fN * 2.0) * 0.137, 0).a;
float top0 = 1.0 - smoothstep(Deep1.a - 2.0, Deep1.a + 4.0, d);                     // only the youngest ice is really white
float3 skin = lerp(lerp(lit, body, 0.45), float3(0.90, 0.95, 1.0), (0.14 + 0.26 * top0) * (1.0 - inner) * (1.0 - star * 0.8) + max(edge, 0.0) * 0.32) * (0.92 + 0.12 * tile) * lerp(1.0, 0.86 + 0.28 * hgt, near);
Base = lerp(body * 0.10 + 0.012, skin * 0.82, frost);
float3 sm = I.Tri(SnowM, SnowMSampler, L * 0.35, w3).rgb;
// snow in the shade is blue
Base = lerp(Base, float3(0.86, 0.90, 0.96) * lerp(1.0, float3(0.52, 0.76, 1.08), saturate(here.g * here.g * 14.0) * (1.0 - fall * 0.5)) * (0.90 + 0.14 * sm.r), snow);

// ---- what comes out by itself
float room = loose ? 0.85 : lerp(0.46, 1.0, sky) * lerp(0.62, 1.0, open);          // corners and tunnels are darker, but never black
float3 c = in0 * room * lerp(1.0, 0.42, frost) * (1.0 - snow * 0.62) + inside * room * (1.0 - snow) * (1.0 - frost * 0.6);
c += snow * float3(0.60, 0.74, 0.96) * skyC * 0.40 * (0.35 + 0.65 * sky);      // snow shines a little by itself: the light wanders around in it
if (star > 0.0)
{
	for (int j = 0; j < 3; ++j)
	{
		float3 q = (L + refract(-V, sN, 0.76) * (0.2 + j * 1.1)) * (2.1 - j * 0.45);
		float h = frac(sin(dot(floor(q), float3(127.1, 311.7, 74.7)) + j) * 43758.5);
		float s = smoothstep(0.86, 0.99, h) * smoothstep(0.32, 0.0, length(frac(q) - 0.5 - (frac(h * float3(17.0, 31.0, 57.0)) - 0.5) * 0.4));
		c += s * star * (1.0 + 0.6 * sin(Tm * 1.7 + h * 300.0)) * lerp(float3(0.65, 0.85, 1.0), float3(1.0, 0.85, 0.7), frac(h * 91.0)) * (2.6 - j * 0.6) * (0.35 + inner);
	}
}
c += (rose * float3(1.0, 0.22, 0.40) + star * float3(0.25, 0.30, 1.0)) * Heart.x * (0.08 + 0.45 * inner) * (0.4 + 0.6 * n1.r);
if (emit > 0.0)
{
	float vein = smoothstep(0.30, 0.05, n1.g) * 0.7 + smoothstep(0.24, 0.04, n2.g) * 0.4, breath = 0.75 + 0.25 * sin(Tm * 0.7 + L.z * 0.25 + n1.r * 9.0);
	c += lerp(lit, deep, 0.25) * emit * breath * (0.25 + 0.85 * inner + vein * (0.5 + 1.4 * inner)) * (1.0 - snow * 0.85);
}
if (Sonar.w > 0.0)
{
	float q = Sonar.w - distance(L, Sonar.xyz), ring = smoothstep(-0.5, 0.1, q) * exp(-max(q, 0.0) * 0.55);
	c += float3(0.25, 0.95, 1.0) * ring * (0.55 + 0.45 * step(0.5, frac(q * 0.9))) * exp(-Sonar.w * 0.05) * 1.4;
}
c += inner0 * (1.0 - snow * 0.5);
c += lit * float3(1.0, 0.52, 0.26) * hot * 0.22;                                     // still warm
// sparkles stay the same size on the screen
if (dist < 40.0)
{
	float3 H = normalize(SunDir.xyz + V);
	float l = log2(210.0 / max(dist, 0.8)), s0 = exp2(floor(l)), g = lerp(I.Glint(L, H, s0, 60.0), I.Glint(L, H, s0 * 2.0, 60.0), frac(l));
	c += (sunC * 0.55 * exp(-here.g * here.g * 40.0) + skyC * 0.04) * g * (snow * 2.2 + (1.0 - snow) * (1.0 - inner * 0.8) * 0.9 * (1.0 - wet)) * smoothstep(40.0, 8.0, dist);
}
// light thrown up by the waves
if (P.z < 4.5 && P.z > 0.0)
{
	float cau = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.16 + Tm * 0.02, Tm * 0.05), 0).g * Noise3.SampleLevel(Noise3Sampler, float3(P.yx * 0.13 - Tm * 0.017, Tm * 0.04 + 0.4), 0).g;
	float web = smoothstep(0.30, 0.06, cau);
	c += lit * sunC * web * smoothstep(4.5, 0.2, P.z) * saturate(0.75 - sN.z) * 0.10 * exp(-here.g * here.g * 12.0);
}

// ---- the surface itself
float tide = smoothstep(1.1, 0.1, P.z + n2.r * 0.6) * step(-0.3, P.z);
Base *= 1.0 - tide * 0.3;
wet = max(wet, tide * 0.7);
Rough = lerp(lerp(0.58, 0.24, inner), 0.07, saturate(wet * 1.2)) + (hgt - 0.5) * 0.10 * near;
Rough = lerp(Rough, 0.78, snow);
Rough = clamp(Rough + (1.0 - near) * 0.10, 0.05, 1.0);
Spec = lerp(0.42, 0.25, snow);
float3 sn = I.Tri(SnowN, SnowNSampler, L * 0.35, w3).rgb - 0.5;
Nrm = normalize(lerp(Nn, normalize(N0 + float3(sn.xy, 0) * 0.8 * near), snow));
Occ = sky * lerp(0.45, 1.0, open);
Under = lit * 0.34 * (1.0 - snow * 0.6);
Thick = lerp(0.35, 0.75, frost);
return c;
