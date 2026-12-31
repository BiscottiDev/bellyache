//! model DefaultLit
//! flags worldnormal
//! in N VertexNormal
//! in V View
//! in C Colour
//! in LA ColourAlpha
//! in A UV 0
//! in B UV 1
//! in D UV 2
//! in E UV 3
//! in WP World
//! in Tm Time
//! param Top vector 0.62,0.86,1.0,1
//! param Deep vector 0.10,0.42,0.75,1
//! param Accent vector 1.0,0.30,0.05,1
//! param Live vector 1,0,0.35,99
//! param Race vector 0,1,0,0
//! param Lamps vector 1.0,0.76,0.46,0
//! param IceN texture /Game/Tip/Tex/T_ice_n mask
//! param IceM texture /Game/Tip/Tex/T_ice_m mask
//! param Lake texture /Game/Tip/Tex/T_lake_m mask
//! param Drift texture /Game/Tip/Tex/T_drift_m mask
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Signs texture /Game/Tip/Tex/T_race colour
//! global SunDir SunCol AmbSky AmbGround Sea Beat
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Metal float Metallic
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
#include "aurora.hlsl"
// Everything a circuit is made of, one kind per triangle (C.r, see EBellyLook). C.g: light or height of the thing, C.b: near a barrier.
// Live: x -, y how much of the accent colour, z how bright lamps are, w how many of the numbered lamps burn.
// Race: x speed of the one who looks (m/s), y how strong the racing line is drawn, z how dark the day is, w how strong the northern lights are.
// Lamps: the light of the masts beside the track, a: up to this distance (metres) real lights do it. C.a: how much of it arrives here
struct FRace
{
	FTip T;
	/** 1 inside a stripe that is half as wide as its period, soft over one pixel */
	float Stripe(float x) { float w = max(fwidth(x), 1e-4); return saturate((0.25 - abs(frac(x) - 0.5)) / w + 0.5); }
	/** 1 between two values */
	float Band(float x, float a, float b) { float w = max(fwidth(x), 1e-4); return saturate((x - a) / w + 0.5) * saturate((b - x) / w + 0.5); }
	/** Crystals as large as a pixel, each with a mirror of its own. Their size goes in steps of two, so that they stay where they are */
	float Glint(float3 P, float3 n, float3 v, float3 l, float px)
	{
		float lod = log2(max(px * 1.5, 0.014) / 0.014), size = 0.014 * exp2(floor(lod)), k = frac(lod), sum = 0.0;
		for (int i = 0; i < 2; ++i)
		{
			float3 q = P / (size * (i ? 2.0 : 1.0)), id = floor(q);
			float3 h = T.Hash3(id - 512.0 * floor(id / 512.0)), m = normalize(n + (h - 0.5) * 1.5);
			sum += pow(saturate(dot(reflect(-l, m), v)), 70.0) * smoothstep(0.5, 0.1, length(frac(q) - 0.5)) * (i ? k : 1.0 - k);
		}
		return sum * saturate(1.6 - px * 9.0);
	}};
FRace R;
R.T = T;
float3 P = WSDemote(WP) * 0.01, n = normalize(N), v = normalize(V);
float eye = length(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative) * 0.01;      // metres to whoever looks
float2 wind = float2(0.872, 0.489), blown = float2(dot(P.xy, wind), dot(P.xy, float2(-wind.y, wind.x)));      // a place as the wind sees it
int kind = (int)floor(C.r * 255.0 / 8.0 + 0.5);
float px = max(length(ddx(P)), length(ddy(P)));                    // metres in a pixel
float near = saturate(1.35 - px * 22.0), mid = saturate(1.3 - px * 5.0);
float wrap = saturate(dot(n, SunDir.xyz) * 0.5 + 0.5), night = saturate(Race.z);
float through = pow(saturate(dot(-v, normalize(SunDir.xyz + n * 0.3))), 3.0);
float f = pow(1.0 - saturate(dot(n, v)), 4.0);
float3 glow = 0, paint = float3(B, D.x);
Base = 0.5; Rough = 0.5; Metal = 0.0; Spec = 0.5; Occ = 1.0; Nrm = n;

if (kind == 0)
{
	// ---- the road. A: metres to the right, metres along; B: half its width, where the best line is; D: speed there, metres to the start line; E: bend, kerb
	float u = A.x, way = A.y, side = B.x - abs(u), off = u - B.y, lap = C.g;
	float4 patches = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.021, 0.61), 0), small = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.13, 0.27), 0);
	float4 lines_ = Noise3.SampleLevel(Noise3Sampler, float3(u * 0.145, way / 96.0, 0.33), 0), fine_ = Noise3.SampleLevel(Noise3Sampler, float3(u * 0.62, way / 48.0, 0.71), 0);
	float2 bump = IceN.Sample(IceNSampler, float2(u / 3.0, way / 8.0)).rg - 0.5;
	float groove = exp(-off * off * 0.42) * lap;
	// one looks into it: what lies deep passes more slowly than what lies on top. Cracks are walls that go down
	float3 rd = refract(-v, n, 0.763);
	float2 slide = rd.xy / max(-rd.z, 0.30), turned = float2(P.y, -P.x);
	float skin = Lake.Sample(LakeSampler, P.xy / 7.3).r * 0.75 + Lake.Sample(LakeSampler, turned / 19.0 + 0.37).r, walls = 0.0;
	for (int i = 1; i <= 5; ++i)
	{
		float2 q = P.xy + slide * (0.05 * i * (0.6 + 0.4 * i));
		walls += (Lake.Sample(LakeSampler, q / 7.3).r * 0.6 + Lake.Sample(LakeSampler, float2(q.y, -q.x) / 19.0 + 0.37).r) * exp(-i * 0.36);
	}
	float2 deep1 = P.xy + slide * 0.42, deep2 = P.xy + slide * 1.2;
	float air = Lake.Sample(LakeSampler, deep1 / 6.1 + 0.2).b, veins = Lake.Sample(LakeSampler, deep2 / 14.0).g;
	float milky = smoothstep(0.38, 0.66, patches.r);                     // 0 black ice, 1 full of air
	float3 dark = Deep.rgb * Deep.rgb * 0.60, light = Top.rgb * Top.rgb * 0.82;
	float3 ice = lerp(dark, light, saturate(0.10 + milky * 0.30 + veins * (0.42 + 0.5 * milky) + walls * 0.26 - groove * 0.14));
	ice = lerp(ice, light * 1.12, air * 0.55);
	Base = ice;
	// scratches of ten thousand bellies, all of them going the same way
	float scratch = smoothstep(0.56, 0.74, lines_.r) * 0.55 + smoothstep(0.60, 0.80, fine_.r) * 0.45 * mid;
	float frost = smoothstep(0.52, 0.76, patches.r * 0.70 + small.r * 0.30) * 0.40 * (1.0 - groove * 0.8);
	// loose snow collects at the edges, and never in a straight line
	float edge = smoothstep(1.45 + small.r * 1.7, 0.05, side);
	// powder on its way to somewhere else
	float wisp = Noise3.SampleLevel(Noise3Sampler, float3(blown.x * 0.020 - Tm * 0.15, blown.y * 0.16 + small.g * 0.16, 0.45), 0).r * 0.6 + Noise3.SampleLevel(Noise3Sampler, float3(blown.x * 0.062 - Tm * 0.40, blown.y * 0.45 + small.r * 0.2, 0.83), 0).r * 0.4;
	float powder = smoothstep(0.53, 0.74, wisp) * (0.30 + 0.35 * smoothstep(0.35, 0.65, patches.g));
	float white = saturate(frost + edge * 0.92 + scratch * (0.16 + groove * 0.20) + skin * 0.62 + powder * 0.85);
	Base = lerp(Base, lerp(Top.rgb, 1.0, 0.70) * 0.86, white);
	Rough = lerp(lerp(0.12, 0.05, groove), 0.62, saturate(white * 1.1)); Spec = 0.62;
	Nrm = normalize(n + float3(bump * 0.15 * near + (small.rg - 0.5) * 0.06 * mid, 0.0));
	glow = ice * (AmbSky.rgb * lerp(0.26, 0.15, night) + SunCol.rgb * (wrap * 0.13 + through * 0.42)) * (1.0 - white * 0.75);
	// the snow at the edge has its own soft light, and it glitters
	glow += float3(0.60, 0.76, 1.0) * AmbSky.rgb * 0.16 * white + SunCol.rgb * R.Glint(P, n, v, SunDir.xyz, px) * (0.25 + white) * 2.0;
	if (Race.w > 0.01)
	{
		// the sky is on fire, and the ice has seen it
		FNorth North; North.N = Noise3; North.S = Noise3Sampler; North.Time = Sea.x;
		float3 up = reflect(-v, normalize(n + float3((small.rg - 0.5) * 0.07 + bump * 0.05 * near, 0.0)));
		glow += North.Look(up, InterleavedGradientNoise(Parameters.SvPosition.xy, ResolvedView.StateFrameIndexMod8), 8) * Race.w * (0.10 + 0.95 * f) * (1.0 - white * 0.8);
	}
	// ribs across the way: this is how one sees how fast it is
	float rib = R.Band(frac(way / 8.0) * 8.0, 0.0, 0.12) * 0.22;
	Base = lerp(Base, lerp(Top.rgb, 1.0, 0.8) * 0.85, rib * (1.0 - edge));	// ---- paint
	float3 red = float3(0.64, 0.035, 0.025), chalk = float3(0.84, 0.86, 0.88);
	float line1 = R.Band(side, 0.30, 0.50) * lap;
	float curb = smoothstep(0.25, 0.65, E.y * sign(u)) * lap * R.Band(side, -0.5, 1.10);
	float3 stripes = lerp(chalk, red, R.Stripe(way / 3.0));
	float worn = 0.90 - 0.35 * smoothstep(0.45, 0.75, small.g);
	float tape = (1.0 - lap) * R.Band(side, 0.16, 0.42);
	Base = lerp(Base, red, line1 * worn * (1.0 - curb));
	Base = lerp(Base, lerp(float3(0.85, 0.42, 0.02), float3(0.02, 0.02, 0.02), R.Stripe((way + u) / 1.5)), tape * 0.9);
	Base = lerp(Base, stripes, curb * worn);
	float painted = max(max(line1, curb) * worn, tape);
	Rough = lerp(Rough, 0.42, painted); glow *= 1.0 - painted;
	float s = D.y;
	if (abs(s) < 60.0 && lap > 0.5)
	{
		// the line, and a place for everybody
		float2 sq = floor(float2(u, s) / 0.55);
		float k = R.Band(s, -1.1, 1.1);
		Base = lerp(Base, frac((sq.x + sq.y) * 0.5) > 0.25 ? 0.86 : 0.02, k); Rough = lerp(Rough, 0.45, k); glow *= 1.0 - k;
		float slot = round((-s - 4.1) / 3.4), at = -4.1 - slot * 3.4, lane = fmod(abs(slot), 2.0) > 0.5 ? 2.1 : -2.1;
		float g = step(-0.5, slot) * step(slot, 7.5) * max(R.Band(s, at - 0.10, at + 0.10) * R.Band(abs(u - lane), -1.0, 0.95), R.Band(s, at - 1.2, at) * R.Band(abs(u - lane), 0.80, 0.95));
		Base = lerp(Base, chalk, g * 0.9); Rough = lerp(Rough, 0.45, g);
	}
	// ---- the best way, and whether you are too fast for it
	if (Race.y > 0.01 && lap > 0.5)
	{
		// thin arrow heads of light, frozen into the ice. Not below the eyes, and not at the end of the world
		float w = frac(way / 4.0) * 4.0 + abs(off) * 0.95, see = smoothstep(4.0, 11.0, eye) * smoothstep(260.0, 140.0, eye) * step(2.0, abs(s)) * Race.y;
		float a = R.Band(w, 1.0, 1.62) * R.Band(abs(off), -1.0, 0.56), halo = smoothstep(1.05, 0.10, abs(off)) * smoothstep(1.5, 0.0, abs(w - 1.3));
		float r = Race.x / max(D.x, 6.0);
		float3 c = lerp(float3(0.02, 0.55, 1.0), float3(1.0, 0.62, 0.02), smoothstep(0.90, 0.99, r));
		c = lerp(c, float3(1.0, 0.03, 0.01), smoothstep(1.00, 1.10, r));
		Base = lerp(Base, c * 0.6, a * see * 0.85); Rough = lerp(Rough, 0.3, a * see);
		glow = lerp(glow, c * (0.55 + 0.35 * night), a * see * 0.85) + c * halo * see * 0.075;
	}	Occ = 1.0 - 0.55 * exp(-max(side, 0.0) * 1.5) * saturate(C.b * 1.3);
	glow += lerp(Top.rgb, 1.0, 0.5) * AmbSky.rgb * f * 0.10;
}
else if (kind == 1)
{
	// ---- snow, and rock where it is too steep for it
	float4 big = Noise3.SampleLevel(Noise3Sampler, P * 0.0061, 0), some = Noise3.SampleLevel(Noise3Sampler, P * 0.037, 0);
	float3 d1 = Drift.Sample(DriftSampler, blown / 13.0).rgb, d2 = Drift.Sample(DriftSampler, blown / 57.0 + 0.31).rgb;
	float2 lean = (d1.rg - 0.5) * 0.85 + (d2.rg - 0.5) * 1.35;
	lean = wind * lean.x + float2(-wind.y, wind.x) * lean.y;
	float steep = n.z + (some.r - 0.5) * 0.34 + (big.r - 0.5) * 0.20;
	float rock = smoothstep(0.72, 0.60, steep) * step(0.9, C.g), high = d1.b * 0.45 + d2.b * 0.55;
	Nrm = normalize(n + float3(lean, 0.0) * (1.0 - rock * 0.5) + (some.rgb - 0.5) * rock * 0.9);
	// backs are white, hollows are blue
	float3 snow = lerp(float3(0.50, 0.68, 0.92), float3(0.80, 0.85, 0.92), smoothstep(0.20, 0.66, high + (some.g - 0.5) * 0.35)) * (0.90 + 0.16 * some.g);
	float layer = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.012, P.z * 0.11), 0).r, ledge = smoothstep(0.52, 0.66, layer + (some.b - 0.5) * 0.4) * smoothstep(0.30, 0.62, steep);
	float3 stone = lerp(float3(0.050, 0.056, 0.074), float3(0.20, 0.205, 0.225), saturate(layer * 1.5 - 0.2)) * (0.72 + 0.56 * some.g);
	rock *= 1.0 - ledge * 0.85;
	Base = lerp(snow, stone, rock) * lerp(0.55, 1.0, C.g);
	Rough = lerp(0.82, 0.70, rock); Spec = lerp(0.24, 0.35, rock);
	// where the sea licks at it
	float shore = smoothstep(2.4, 0.5, P.z + (some.r - 0.5) * 1.8) * step(0.9, C.g);
	Base = lerp(Base, lerp(Top.rgb, Deep.rgb, 0.55) * 0.55, shore); Rough = lerp(Rough, 0.16, shore);
	// light goes into snow and comes out again somewhere else, a little bluer
	float toSun = dot(Nrm, SunDir.xyz), soft = saturate((toSun + 0.45) / 1.45) - saturate(toSun);
	glow = (float3(0.52, 0.72, 1.0) * AmbSky.rgb * (0.12 + 0.14 * high) + SunCol.rgb * float3(0.62, 0.80, 1.0) * soft * 0.40) * (1.0 - rock * 0.9) * (1.0 - shore * 0.6) * C.g;
	Occ = lerp(0.55, 1.0, C.g) * lerp(1.0, 0.78, smoothstep(0.45, 0.10, high));
	glow += SunCol.rgb * R.Glint(P, Nrm, v, SunDir.xyz, px) * (1.0 - rock) * (1.0 - shore) * 3.2;
	// powder runs over the backs, close to the ground
	float wisp = Noise3.SampleLevel(Noise3Sampler, float3(blown.x * 0.018 - Tm * 0.13, blown.y * 0.12, 0.45), 0).r;
	glow += smoothstep(0.56, 0.74, wisp) * (AmbSky.rgb * 0.10 + SunCol.rgb * 0.07) * (1.0 - rock) * C.g;
}else if (kind == 2)
{
	// ---- where the ice breaks off
	float2 uv = abs(n.x) > abs(n.y) ? P.yz : P.xz;
	float4 some = Noise3.SampleLevel(Noise3Sampler, P * 0.045, 0);
	float3 im = IceM.Sample(IceMSampler, uv * 0.14).rgb;
	float lay = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.02, P.z * 0.16), 0).r;
	float3 ice = lerp(Deep.rgb * 0.8, Top.rgb, saturate(C.g * 0.85 + (lay - 0.5) * 0.8));
	Base = lerp(ice * ice * 0.75, lerp(Top.rgb, 1.0, 0.5) * 0.8, saturate(im.r * 0.6 * mid + smoothstep(0.90, 1.0, C.g) * 0.7 + smoothstep(0.62, 0.78, lay) * 0.35));
	Rough = 0.30 + 0.3 * some.r;
	Nrm = normalize(n + (some.rgb - 0.5) * 0.5);
	glow = ice * ice * (AmbSky.rgb * 0.34 + SunCol.rgb * (wrap * 0.14 + through * 0.4)) * (0.35 + 0.65 * C.g);
	Occ = 0.35 + 0.65 * C.g;
}
else if (kind == 3)
{
	// ---- something written. A: place in it, B and D: which cells of the picture
	float2 cells = float2(512.0, 64.0) * D, in_ = lerp(2.0 / cells, 1.0 - 2.0 / cells, saturate(A));
	Base = Signs.Sample(SignsSampler, (B + in_ * D) / float2(8.0, 32.0)).rgb;
	Rough = 0.42;
	float splash = smoothstep(0.80, 1.05, A.y + (Noise3.SampleLevel(Noise3Sampler, P * 0.31, 0).r - 0.5) * 0.7) * step(E.x, 0.05);
	Base = lerp(Base, float3(0.80, 0.86, 0.94), splash * 0.85); Rough = lerp(Rough, 0.85, splash);
	glow = Base * (AmbSky.rgb * 0.10 + E.x * 0.22 + night * (0.10 + E.x * 0.8));
}
else if (kind == 4)
{
	float k = R.Stripe((A.x + A.y) / 1.5);
	Base = lerp(float3(0.84, 0.83, 0.80), paint, k); Rough = 0.40; glow = Base * (AmbSky.rgb * 0.05 + night * 0.06);
}
else if (kind == 5)
{
	float2 c = floor(A / 0.42);
	Base = frac((c.x + c.y) * 0.5) > 0.25 ? float3(0.86, 0.86, 0.84) : float3(0.02, 0.02, 0.025); Rough = 0.5; glow = Base * (AmbSky.rgb * 0.08 + night * 0.10);
}
else if (kind == 6)
{
	// ---- lamps. Some have a number and wait for their turn
	float3 on = lerp(paint, Accent.rgb, Live.y);
	float lit = E.x < 0.5 ? 1.0 : step(E.x, Live.w + 0.5);
	if (E.x > 0.5) on = Live.y > 0.5 ? float3(0.05, 1.0, 0.22) : paint;
	Base = lerp(0.03, on * 0.4, lit); Rough = 0.35;
	glow = on * lit * (0.6 + 4.0 * Live.z);
}
else if (kind == 13)
{
	// ---- bulbs of a fair: the light runs through them. E.x: when it is their turn
	float run = frac(E.x / 12.0 - Tm * 0.55), on = 0.30 + 0.70 * smoothstep(0.55, 0.95, run) + 0.35 * step(0.985, R.T.Hash1(floor(float3(E.x, Tm * 9.0, P.z))));
	Base = paint * 0.5; Rough = 0.3;
	glow = paint * on * (0.35 + 5.5 * night) * (1.0 + Beat.w * (0.9 * exp(-4.5 * frac(Tm * Beat.y + Beat.x)) - 0.25));
}
else if (kind == 7)
{
	// ---- a push: arrows that run ahead of you. A: metres along, -1..1 across; E: 0 a patch, 1 the whole width; metres long
	float x = E.x > 0.5 ? frac(A.y * 2.0) * 2.0 - 1.0 : A.y;
	float w = frac((A.x - Tm * 7.0) / 1.6 + abs(x) * 0.62), a = R.Band(w, 0.04, 0.52) * R.Band(abs(A.y), -1.0, 0.95);
	float rim = max(R.Band(abs(A.y), 0.95, 1.1), 0.0);
	float3 c = E.x > 0.5 ? float3(0.05, 0.75, 1.0) : Accent.rgb;
	Base = lerp(float3(0.02, 0.025, 0.05), c, max(a, rim)); Rough = 0.32;
	glow = c * max(a, rim) * (1.3 + 1.2 * night);
}
else if (kind == 8)
{
	float s = Noise3.SampleLevel(Noise3Sampler, P * 0.21, 0).r;
	Base = paint * (0.75 + 0.5 * s); Metal = 0.6; Rough = 0.42 + 0.3 * s;
	float bolt = smoothstep(0.10, 0.07, length(float2(frac(A.x / 1.0) - 0.5, frac(A.y / 0.55) - 0.5) * float2(1.0, 0.55))) * near;
	Base *= 1.0 - bolt * 0.4;
}
else if (kind == 9)
{
	// ---- icebergs far away
	float lay = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.004, P.z * 0.045), 0).r;
	Base = lerp(Deep.rgb * 0.8 + 0.12, lerp(Top.rgb, 1.0, 0.55), saturate(C.g * 0.8 + n.z * 0.45 + (lay - 0.5) * 0.4));
	Base = lerp(Base, float3(0.88, 0.92, 0.97), smoothstep(0.35, 0.75, n.z));
	Rough = 0.6;
	glow = Deep.rgb * (AmbSky.rgb * 0.22 + SunCol.rgb * through * 0.25) * (1.0 - saturate(n.z));
}
else if (kind == 10)
{
	Base = float3(0.78, 0.79, 0.80); Metal = 1.0; Rough = 0.24; glow = AmbSky.rgb * 0.05;
}
else if (kind == 12)
{
	// ---- arrows on the ice, to the side where somebody was brave once. E.x: which side
	float x = A.x - E.y * 0.5, y = A.y * E.x, w = y * 1.35 + abs(x) * 0.36;
	float a = R.Band(frac(w), 0.10, 0.60) * R.Band(abs(x), -1.0, E.y * 0.5 - 0.1) * R.Band(abs(A.y), -1.0, 0.97);
	float4 small = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.13, 0.27), 0);
	float3 ice = lerp(Top.rgb, Deep.rgb, 0.4);
	Base = lerp(ice * ice * 0.85, float3(1.0, 0.36, 0.01), a * (0.95 - 0.4 * smoothstep(0.45, 0.75, small.g))); Rough = lerp(0.12, 0.45, a);
	glow = lerp(ice * ice * AmbSky.rgb * 0.25, float3(1.0, 0.30, 0.01) * (0.22 + 0.4 * night), a);
}
else
{
	// ---- paint, with snow on whatever is level
	float s = Noise3.SampleLevel(Noise3Sampler, P * 0.17, 0).r;
	Base = paint * (0.90 + 0.2 * s); Rough = 0.50;
	float dust = smoothstep(0.70, 0.92, n.z + (s - 0.5) * 0.5) * 0.75;
	Base = lerp(Base, float3(0.82, 0.87, 0.95), dust); Rough = lerp(Rough, 0.85, dust);
	glow = Base * (AmbSky.rgb * 0.05 + night * 0.03);
}
// the masts beside the track. Where they are near, real lights take over
glow += Base * Lamps.rgb * LA * (Lamps.a > 0.0 ? smoothstep(Lamps.a * 0.72, Lamps.a, eye) : 1.0);
return max(glow, 0.0);