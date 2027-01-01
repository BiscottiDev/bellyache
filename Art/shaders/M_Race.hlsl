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
//! param Place vector 0,1000,0,0
//! param Edge vector 0.25,0.75,1.0,1
//! param Hole0 vector 0,0,0,0
//! param Hole1 vector 0,0,0,0
//! param Hole2 vector 0,0,0,0
//! param Hole3 vector 0,0,0,0
//! param Hole4 vector 0,0,0,0
//! param Hole5 vector 0,0,0,0
//! param Hole6 vector 0,0,0,0
//! param Hole7 vector 0,0,0,0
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
// Place: x what kind of place this is (EBellyWorld). Edge: the light along roads without barriers; in the sky it has all colours
// Hole0..7: openings in the ceiling of a cave, metres, a: how wide. The sun comes in there, and nowhere else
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
	}
	/** The colours of the northern lights, one after the other round the lap (BellyMesh::Glow) */
	float3 Hue(float share)
	{
		float k = frac(share) * 10.0, t = frac(k);
		int i = (int)k % 5, j = (i + 1) % 5;
		const float3 all[5] = { float3(0.04, 1.0, 0.34), float3(0.03, 0.66, 1.0), float3(0.42, 0.12, 1.0), float3(1.0, 0.10, 0.52), float3(0.03, 0.80, 0.86) };
		return lerp(all[i], all[j], t * t * (3.0 - 2.0 * t));
	}
	/** What is so hot that it shines. 0..1 */
	float3 Fire(float h) { return float3(1.0, 0.115, 0.010) * h * 1.7 + float3(1.0, 0.46, 0.055) * h * h * h * 3.4 + 0.6 * pow(max(h, 0.0), 8.0); }
	/** Which way the ground leans where stones fell on it for four billion years. p: in sizes of the largest of them */
	float2 Craters(float2 p)
	{
		float2 id = floor(p), sum = 0.0;
		for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
		{
			float2 c = id + float2(x, y), h = T.Hash2(c - 512.0 * floor(c / 512.0)), q = p - c - 0.5 - (h.yx - 0.5) * 0.7;
			float r = 0.07 + 0.36 * h.x * h.x * h.x, l = length(q), d = l / r;
			if (d > 1.8) continue;
			float rim = 0.26 * exp(-9.0 * (d - 1.0) * (d - 1.0));
			sum += q / max(l, 1e-4) * ((d < 1.0 ? d : 0.0) - 18.0 * (d - 1.0) * rim);
		}
		return sum;
	}
	/** Hollows, one beside the other, as water makes them in ice. Comes back: the way to the middle of the one we are in; edge: 0 on the ridge to the next one */
	float3 Hollow(float3 p, out float edge)
	{
		float3 id = floor(p - 0.5), at = 0.0;
		float a = 9.0, b = 9.0;
		for (int i = 0; i < 8; ++i)
		{
			float3 c = id + float3(i & 1, (i >> 1) & 1, i >> 2), q = c + 0.5 + (T.Hash3(c - 256.0 * floor(c / 256.0)) - 0.5) * 0.62 - p;
			float l = dot(q, q);
			if (l < a) { b = a; a = l; at = q; } else b = min(b, l);
		}
		edge = sqrt(b) - sqrt(a);
		return at;
	}
	/** Where the sun gets to through a hole in the ceiling. h: its middle and how wide it is */
	float Pool(float4 h, float3 p, float3 sun)
	{
		if (h.w < 0.5 || p.z > h.z + 25.0) return 0.0;
		float2 q = p.xy + sun.xy / max(sun.z, 0.25) * (h.z - p.z) - h.xy;
		float l = length(q);
		if (l > h.w * 1.3 + 6.0) return 0.0;
		float a = atan2(q.y, q.x), r = h.w * (0.94 + 0.13 * sin(a * 3.0 + h.w) + 0.08 * sin(a * 7.0 + h.x));
		return smoothstep(r + 3.0, r - 8.0, l);
	}
	/** Lights of little things that live in the dark: some of the cells have one */
	float Sparks(float3 p, float chance, float t)
	{
		float3 id = floor(p), h = T.Hash3(id - 256.0 * floor(id / 256.0));
		return step(1.0 - chance, h.x) * smoothstep(0.30, 0.0, length(frac(p) - 0.3 - 0.4 * h.yzx)) * (0.35 + 0.65 * sin(t * (0.5 + h.z) + h.y * 40.0) * 0.5 + 0.32);
	}
};
FRace R;
R.T = T;
float3 P = WSDemote(WP) * 0.01, n = normalize(N), v = normalize(V);
float eye = length(ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition_CamRelative) * 0.01;      // metres to whoever looks
float2 wind = float2(0.872, 0.489), blown = float2(dot(P.xy, wind), dot(P.xy, float2(-wind.y, wind.x)));      // a place as the wind sees it
int kind = (int)floor(C.r * 255.0 / 8.0 + 0.5), place = (int)(Place.x + 0.5);
float3 Px = ddx(Parameters.WorldPosition_CamRelative) * 0.01, Py = ddy(Parameters.WorldPosition_CamRelative) * 0.01;
float2 Ax = ddx(A), Ay = ddy(A);
float px = max(length(Px), length(Py));                    // metres in a pixel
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
	// where up is not up, the picture lies on the road and not in the world. D.y tells: 200 it is turned; 1000 and more, its edges shine
	// (the rest is the share of the lap); 3000 and more, both
	bool turns = (D.y > 150.0 && D.y < 300.0) || D.y > 2500.0;
	float open_ = smoothstep(600.0, 950.0, D.y);
	float3 Rt = float3(1.0, 0.0, 0.0), Fw = float3(0.0, 1.0, 0.0);
	float2 g = P.xy;
	if (turns)
	{
		float side_ = Ax.x * Ay.y - Ax.y * Ay.x < 0.0 ? -1.0 : 1.0;
		Rt = normalize((Px * Ay.y - Py * Ax.y) * side_ + float3(1e-7, 0.0, 0.0));
		Fw = normalize((Py * Ax.x - Px * Ay.x) * side_ + float3(0.0, 1e-7, 0.0));
		g = A;
		blown = float2(way, u);
	}
	float4 patches = Noise3.SampleLevel(Noise3Sampler, float3(g * 0.021, 0.61), 0), small = Noise3.SampleLevel(Noise3Sampler, float3(g * 0.13, 0.27), 0);
	float4 lines_ = Noise3.SampleLevel(Noise3Sampler, float3(u * 0.145, way / 96.0, 0.33), 0), fine_ = Noise3.SampleLevel(Noise3Sampler, float3(u * 0.62, way / 48.0, 0.71), 0);
	float2 bump = IceN.Sample(IceNSampler, float2(u / 3.0, way / 8.0)).rg - 0.5;
	float groove = exp(-off * off * 0.42) * lap;
	// one looks into it: what lies deep passes more slowly than what lies on top. Cracks are walls that go down
	float3 rd = refract(-v, n, 0.763);
	float2 slide = turns ? float2(dot(rd, Rt), dot(rd, Fw)) / max(-dot(rd, n), 0.30) : rd.xy / max(-rd.z, 0.30), turned = float2(g.y, -g.x);
	float skin = Lake.Sample(LakeSampler, g / 7.3).r * 0.75 + Lake.Sample(LakeSampler, turned / 19.0 + 0.37).r, walls = 0.0;
	for (int i = 1; i <= 5; ++i)
	{
		float2 q = g + slide * (0.05 * i * (0.6 + 0.4 * i));
		walls += (Lake.Sample(LakeSampler, q / 7.3).r * 0.6 + Lake.Sample(LakeSampler, float2(q.y, -q.x) / 19.0 + 0.37).r) * exp(-i * 0.36);
	}
	float2 deep1 = g + slide * 0.42, deep2 = g + slide * 1.2;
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
	float2 rough_ = bump * 0.15 * near + (small.rg - 0.5) * 0.06 * mid;
	Nrm = normalize(n + Rt * rough_.x + Fw * rough_.y);
	glow = ice * (AmbSky.rgb * lerp(0.26, 0.15, night) + SunCol.rgb * (wrap * 0.13 + through * 0.42)) * (1.0 - white * 0.75);
	// the snow at the edge has its own soft light, and it glitters
	glow += float3(0.60, 0.76, 1.0) * AmbSky.rgb * 0.16 * white + SunCol.rgb * R.Glint(P, n, v, SunDir.xyz, px) * (0.25 + white) * 2.0;
	if (Race.w > 0.01)
	{
		// the sky is on fire, and the ice has seen it
		FNorth North; North.N = Noise3; North.S = Noise3Sampler; North.Time = Sea.x;
		float2 lean = (small.rg - 0.5) * 0.07 + bump * 0.05 * near;
		float3 up = reflect(-v, normalize(n + Rt * lean.x + Fw * lean.y));
		if (up.z > 0.01) glow += North.Look(up, InterleavedGradientNoise(Parameters.SvPosition.xy, ResolvedView.StateFrameIndexMod8), 8) * Race.w * (0.10 + 0.95 * f) * (1.0 - white * 0.8);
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
	// what runs along an open edge shines into the ice
	if (open_ > 0.0) glow += (Place.x > 4.5 ? R.Hue(D.y / 1000.0) : Edge.rgb) * (exp(-max(side, 0.0) * 1.15) * 0.34 + 0.018) * (0.45 + 0.55 * night) * open_ * (0.6 + 0.8 * veins + white * 0.5);
}
else if (kind == 1 && place == 1)
{
	// ---- inside of an iceberg. Water has licked hollows into the walls, one beside the other, and behind them, somewhere, is the day
	float4 big = Noise3.SampleLevel(Noise3Sampler, P * 0.0019, 0), some = Noise3.SampleLevel(Noise3Sampler, P * 0.043, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.31, 0);
	// the large ones one sees from everywhere, the small ones only from close by
	float e0 = 1.0, e1 = 1.0, e2 = 1.0, near1 = saturate(1.5 - px * 2.4), near2 = saturate(1.4 - px * 8.0);
	float3 h0 = R.Hollow(P / float3(33.0, 33.0, 21.0) + (big.gbr - 0.5) * 0.9 + (some.rgb - 0.5) * 0.20, e0), h1 = R.Hollow(P / float3(10.5, 10.5, 8.0) + (some.rgb - 0.5) * 0.55, e1), h2 = 0.0;
	float sunk = smoothstep(0.0, 0.58, e0);
	if (near2 > 0.0) h2 = R.Hollow(P / 3.4 + (some.gbr - 0.5) * 0.5, e2);
	// snow lies where it can, and beside the track
	float frost = saturate(smoothstep(0.66, 0.96, n.z + (some.r - 0.5) * 0.40 + (big.g - 0.5) * 0.30) * 0.96 + E.x * smoothstep(0.35, 0.6, some.g + E.x * 0.3));
	Nrm = normalize(n + (h0 * 0.62 + h1 * 0.95 * near1 + h2 * 0.36 * near2) * (1.0 - frost * 0.92) + (some.rgb - 0.5) * 0.16 * saturate(1.3 - px * 1.4) + (fine.rgb - 0.5) * 0.10 * mid);
	// E.y: how close the next opening is
	float day_ = saturate(E.y), clear = smoothstep(0.36, 0.70, big.g * 0.7 + big.r * 0.3), ridge = smoothstep(0.24, 0.0, e1) * near1 * 0.75 + smoothstep(0.20, 0.0, e2) * near2 * 0.35;
	// what fell in one winter, and what fell in the next
	float lay = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.004, P.z * 0.085 + (some.b - 0.5) * 0.10), 0).r, band = smoothstep(0.54, 0.62, lay) * smoothstep(0.74, 0.62, lay);
	float3 abyss = Deep.rgb * Deep.rgb * float3(0.30, 0.42, 0.62), lagoon = Top.rgb * float3(0.24, 0.72, 0.96);
	float3 ice = lerp(abyss, lagoon, saturate(0.26 + 0.34 * clear + 0.75 * day_ * day_ + 0.14 * band - 0.24 * sunk));
	Base = lerp(ice * 0.75, lerp(Top.rgb, 1.0, 0.72) * (0.76 + 0.12 * some.g), frost) * lerp(0.6, 1.0, C.g);
	// far away it must not mirror the whole hall: that only makes spots
	Rough = lerp(0.16 + 0.12 * fine.g + 0.50 * saturate(px * 2.4), 0.74, frost); Spec = lerp(lerp(0.22, 0.50, near1), 0.26, frost);
	float3 day = AmbSky.rgb * 1.15 + SunCol.rgb * 1.25;
	float edge = pow(1.0 - saturate(dot(Nrm, v)), 2.2), high = saturate(P.z / 110.0);
	glow = ice * day * (0.15 + 0.14 * high + 0.26 * clear * high + 2.9 * day_ * day_ + 0.34 * edge * near1) * lerp(1.45, 0.66, sunk) * (1.0 - frost * 0.7);
	// where two of them meet the ice is thin, and it is a little brighter behind it
	glow += lagoon * day * smoothstep(0.16, 0.0, e0) * (0.05 + 0.10 * high + 0.55 * day_) * (1.0 - frost);
	// ridges are thin: more of it comes through
	glow += lagoon * day * ridge * (0.05 + 1.0 * day_ * day_ + 0.10 * high) * (1.0 - frost);
	glow += ice * float3(0.05, 1.0, 0.52) * Race.w * (0.03 + 0.30 * clear * high + 1.5 * day_ * day_) * (1.0 - frost * 0.7);
	glow += float3(0.42, 0.70, 1.0) * AmbSky.rgb * frost * 0.15 + SunCol.rgb * R.Glint(P, Nrm, v, SunDir.xyz, px) * (0.25 + frost) * 2.6;
	Occ = lerp(0.55, 1.0, C.g);
}else if (kind == 1 && place == 2)
{
	// ---- a volcano that has seen snow. Black, white, and in between something that has not cooled down yet
	float4 big = Noise3.SampleLevel(Noise3Sampler, P * 0.0061, 0), some = Noise3.SampleLevel(Noise3Sampler, P * 0.037, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.19, 0);
	float layer = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.012, P.z * 0.11), 0).r;
	float3 stone = lerp(float3(0.016, 0.015, 0.017), float3(0.105, 0.086, 0.080), saturate(layer * 1.35 - 0.28 + (fine.r - 0.5) * 0.6));
	float ash = smoothstep(0.72, 0.96, n.z + (some.b - 0.5) * 0.25);
	stone = lerp(stone, float3(0.078, 0.066, 0.062) * (0.7 + 0.6 * fine.g), ash * 0.65);
	float cap = smoothstep(96.0, 150.0, P.z + (big.r - 0.5) * 90.0 + (some.r - 0.5) * 30.0) * smoothstep(0.58, 0.84, n.z + (some.g - 0.5) * 0.34);
	cap = saturate(max(cap, smoothstep(0.40, 0.62, E.x + (some.g - 0.5) * 0.9 + (fine.b - 0.5) * 0.3)));
	float3 d1 = Drift.Sample(DriftSampler, blown / 13.0).rgb;
	Nrm = normalize(n + (some.rgb - 0.5) * 0.7 * (1.0 - cap * 0.7) + (fine.rgb - 0.5) * 0.65 * mid * (1.0 - cap) + float3(wind * (d1.r - 0.5) + float2(-wind.y, wind.x) * (d1.g - 0.5), 0.0) * 0.7 * cap);
	float3 snow = lerp(float3(0.50, 0.58, 0.74), float3(0.80, 0.82, 0.86), smoothstep(0.25, 0.62, d1.b)) * (0.88 + 0.2 * some.g);
	Base = lerp(stone, snow, cap) * lerp(0.6, 1.0, C.g);
	Rough = lerp(0.62 + 0.3 * fine.g, 0.82, cap); Spec = lerp(0.42, 0.24, cap);
	// cracks, and more of them the closer one gets to the lake
	float hot = saturate(smoothstep(20.0, 1.0, P.z + (some.b - 0.5) * 18.0) + 0.95 * smoothstep(0.53, 0.66, big.b + (some.r - 0.5) * 0.16) * smoothstep(165.0, 110.0, P.z)) * (1.0 - cap);
	if (hot > 0.01)
	{
		float2 c1 = abs(float2(Noise3.SampleLevel(Noise3Sampler, P * 0.019 + (fine.rgb - 0.5) * 0.05, 0).b, Noise3.SampleLevel(Noise3Sampler, P * 0.052 + 0.37 + (fine.gbr - 0.5) * 0.05, 0).b) - 0.5);
		float lines_ = smoothstep(0.018, 0.0, c1.x) + 0.7 * smoothstep(0.020, 0.0, c1.y), warm = exp(-c1.x * 26.0) * 0.16 + exp(-c1.y * 26.0) * 0.07;
		float beat = 0.80 + 0.20 * sin(Tm * 0.9 + big.r * 30.0);
		glow = R.Fire(saturate((lines_ * 0.62 + warm) * hot * beat)) * lerp(1.7, 1.0, night);
		Base *= 1.0 - 0.6 * hot * saturate(lines_ + warm * 2.0);
	}
	float toSun = dot(Nrm, SunDir.xyz), soft = saturate((toSun + 0.45) / 1.45) - saturate(toSun);
	glow += (float3(0.60, 0.72, 0.95) * AmbSky.rgb * 0.18 + SunCol.rgb * soft * 0.36) * cap * C.g + SunCol.rgb * R.Glint(P, Nrm, v, SunDir.xyz, px) * cap * 3.0;
	// it lights the undersides of everything
	glow += Base * AmbGround.rgb * saturate(0.35 - n.z * 0.5) * 0.9 * smoothstep(60.0, 5.0, P.z);
	Occ = lerp(0.6, 1.0, C.g);
}
else if (kind == 1 && place == 3)
{
	// ---- the floor of the sea: sand that the current combs, and rock that is covered with everything
	float4 big = Noise3.SampleLevel(Noise3Sampler, P * 0.0071, 0), some = Noise3.SampleLevel(Noise3Sampler, P * 0.039, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.23, 0);
	float3 d1 = Drift.Sample(DriftSampler, blown / 9.0).rgb, d2 = Drift.Sample(DriftSampler, blown / 43.0 + 0.31).rgb;
	float2 lean = (d1.rg - 0.5) * 1.15 * mid + (d2.rg - 0.5) * 0.9;
	lean = wind * lean.x + float2(-wind.y, wind.x) * lean.y;
	float rock = smoothstep(0.80, 0.62, n.z + (some.r - 0.5) * 0.40 + (big.r - 0.5) * 0.34);
	float3 sand = lerp(float3(0.36, 0.33, 0.25), float3(0.70, 0.64, 0.48), saturate(d1.b * 0.5 + d2.b * 0.35 + (some.g - 0.5) * 0.4)) * (0.90 + 0.2 * fine.r);
	float3 stone = lerp(float3(0.060, 0.070, 0.062), float3(0.20, 0.21, 0.17), some.g) * (0.7 + 0.6 * fine.g);
	// a garden
	float hue = Noise3.SampleLevel(Noise3Sampler, P * 0.017 + 0.4, 0).b, grows = smoothstep(0.50, 0.64, some.b * 0.62 + fine.b * 0.38);
	float3 bloom = lerp(lerp(float3(0.66, 0.10, 0.22), float3(0.85, 0.32, 0.05), smoothstep(0.36, 0.46, hue)), lerp(float3(0.34, 0.10, 0.58), float3(0.42, 0.58, 0.10), smoothstep(0.56, 0.66, hue)), smoothstep(0.46, 0.56, hue));
	stone = lerp(stone, bloom * (0.45 + 0.8 * fine.r), grows * 0.85);
	Base = lerp(sand, stone, rock) * lerp(0.6, 1.0, C.g);
	Nrm = normalize(n + float3(lean, 0.0) * (1.0 - rock) + (some.rgb - 0.5) * rock * 0.8 + (fine.rgb - 0.5) * rock * 0.9 * mid);
	Rough = 0.85; Spec = 0.25;
	glow = Base * AmbSky.rgb * 0.16;
	// and when nobody shines a light on it, it does so itself
	if (night > 0.02)
	{
		float alive = (R.Sparks(P * 1.6, 0.05, Tm) * 1.6 + R.Sparks(P * 0.62 + 9.0, 0.035, Tm * 0.7) * 1.3) * saturate(1.5 - px * 7.0) * (0.12 + 0.88 * rock) + rock * grows * 0.10 * (0.6 + 0.4 * sin(Tm * 0.8 + hue * 60.0));
		glow += lerp(float3(0.03, 1.0, 0.72), lerp(float3(0.20, 0.35, 1.0), float3(1.0, 0.16, 0.75), step(0.55, hue)), smoothstep(0.40, 0.52, hue)) * alive * night * 0.85;
	}
	Occ = lerp(0.6, 1.0, C.g);
}
else if (kind == 1 && place == 4)
{
	// ---- dust. Nobody has swept here for a very long time
	float4 big = Noise3.SampleLevel(Noise3Sampler, P * 0.0049, 0), some = Noise3.SampleLevel(Noise3Sampler, P * 0.031, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.27, 0);
	float2 lean = R.Craters(P.xy / 31.0) * 0.60 * saturate(1.6 - px * 0.5) + R.Craters(P.xy / 9.0 + 3.3) * 0.52 * saturate(1.4 - px * 2.2) + R.Craters(P.xy / 2.3 + 7.1) * 0.40 * saturate(1.3 - px * 9.0);
	float rock = smoothstep(0.76, 0.56, n.z + (some.r - 0.5) * 0.30);
	Nrm = normalize(n + float3(lean, 0.0) * (1.0 - rock * 0.6) + (some.rgb - 0.5) * (0.22 + 0.7 * rock) + (fine.rgb - 0.5) * 0.30 * mid);
	float3 dust = lerp(float3(0.155, 0.150, 0.146), float3(0.335, 0.325, 0.310), saturate(big.b * 1.1 + (some.g - 0.5) * 0.7 - 0.05)) * (0.88 + 0.24 * fine.r);
	dust = lerp(dust, float3(0.42, 0.41, 0.395), smoothstep(0.25, 0.9, length(lean)) * 0.35);
	float3 stone = lerp(float3(0.085, 0.082, 0.082), float3(0.27, 0.262, 0.255), some.g) * (0.75 + 0.5 * fine.g);
	// beside the track lies what bellies have thrown off it
	float spray = smoothstep(0.42, 0.70, E.x + (some.b - 0.5) * 0.9);
	Base = lerp(lerp(dust, stone, rock), float3(0.72, 0.77, 0.84), spray * 0.85) * lerp(0.6, 1.0, C.g);
	Rough = lerp(0.93, 0.78, spray); Spec = 0.16;
	// it throws light back to where it came from
	glow = Base * SunCol.rgb * pow(saturate(dot(v, SunDir.xyz)), 5.0) * saturate(dot(Nrm, SunDir.xyz) * 3.0) * 0.35 + SunCol.rgb * R.Glint(P, Nrm, v, SunDir.xyz, px) * spray * 2.0;
	Occ = lerp(0.6, 1.0, C.g);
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
	float2 uv = abs(n.z) > 0.75 ? P.xy : abs(n.x) > abs(n.y) ? P.yz : P.xz;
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
	Base = Signs.Sample(SignsSampler, (B + in_ * D) / float2(8.0, 64.0)).rgb;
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
else if (kind == 14)
{
	// ---- light along the edge of a road without barriers. A: 0..1 across, metres along (starts again every 96). It runs ahead of whoever comes
	float run = frac((A.y - Tm * 46.0) / 32.0), pulse = pow(run, 9.0) + 0.35 * pow(frac(run * 2.0 + 0.37), 14.0);
	float core = 1.0 - pow(abs(A.x * 2.0 - 1.0), 3.0), drum = Beat.w * exp(-4.5 * frac(Tm * Beat.y + Beat.x));
	Base = paint * 0.25 + 0.02; Rough = 0.25;
	glow = lerp(paint, 1.0, 0.10 + 0.35 * pulse) * (0.55 + 0.75 * core) * (0.85 + 0.95 * night + pulse * 2.4 + drum * 0.8);
}
else if (kind == 15)
{
	// ---- lava on its way down. A: -1..1 across, metres along; B.x half its width; E.x how fast; C.g how hot
	float2 q = float2(A.x * B.x, A.y - Tm * E.x);
	float a = Noise3.SampleLevel(Noise3Sampler, float3(q * float2(0.085, 0.030), 0.2 + Tm * 0.006), 0).r, b = Noise3.SampleLevel(Noise3Sampler, float3(q * float2(0.30, 0.11), 0.6), 0).r;
	float skin = smoothstep(0.43, 0.60, a * 0.62 + b * 0.38 + pow(abs(A.x), 4.0) * 0.32), heat = saturate((1.0 - skin * 0.86) * C.g * (0.80 + 0.45 * b));
	Base = float3(0.035, 0.028, 0.028) * (1.0 - heat); Rough = 0.8;
	Nrm = normalize(n + float3(a - 0.5, b - 0.5, 0.0) * 0.6);
	glow = R.Fire(heat) * lerp(2.3, 1.05, night);
}
else if (kind == 16)
{
	// ---- crystals: what they have drunk by day they give back at night. E.x: how much of it
	float deep1 = Noise3.SampleLevel(Noise3Sampler, P * 0.28 - v * 0.22, 0).r, vein = smoothstep(0.55, 0.75, Noise3.SampleLevel(Noise3Sampler, P * 0.55 - v * 0.10, 0).b);
	Base = paint * (0.30 + 0.45 * deep1); Rough = 0.07; Spec = 0.72;
	glow = paint * ((AmbSky.rgb * 0.55 + SunCol.rgb * (0.10 + through * 1.2)) * (0.35 + 0.8 * deep1) + E.x * (0.16 + 0.34 * night) * (0.45 + 0.9 * deep1 + 0.8 * vein) * (1.0 + 0.25 * sin(Tm * 0.7 + P.x * 0.15 + P.y * 0.11))) + lerp(paint, 1.0, 0.4) * f * (AmbSky.rgb * 0.8 + E.x * 0.12);
}
else if (kind == 17)
{
	// ---- stone that somebody has worked on, or time has. Paint: its colour. E.x: how much has settled on it
	float4 some = Noise3.SampleLevel(Noise3Sampler, P * 0.09, 0), fine = Noise3.SampleLevel(Noise3Sampler, P * 0.55, 0);
	float layer = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.03, P.z * 0.26), 0).r;
	Base = paint * (0.55 + 0.55 * layer + 0.45 * (some.r - 0.5) + 0.35 * (fine.r - 0.5) * mid);
	Nrm = normalize(n + (some.rgb - 0.5) * 0.35 + (fine.rgb - 0.5) * 0.45 * mid); Rough = 0.80; Spec = 0.32;
	float lies = smoothstep(0.55, 0.88, n.z + (some.g - 0.5) * 0.6) * E.x;
	Base = lerp(Base, place == 3 ? float3(0.50, 0.46, 0.34) : place == 4 ? float3(0.28, 0.27, 0.26) : place == 2 ? float3(0.075, 0.064, 0.060) : float3(0.80, 0.85, 0.92), lies * 0.85);
	if (place == 3) { float moss = smoothstep(0.52, 0.66, some.b + (fine.b - 0.5) * 0.3); Base = lerp(Base, float3(0.07, 0.17, 0.09), moss * 0.7); glow = float3(0.03, 1.0, 0.72) * R.Sparks(P * 1.6, 0.05, Tm) * saturate(1.5 - px * 7.0) * night * moss; }
	glow += Base * AmbSky.rgb * 0.10;
	if (place == 2) glow += Base * AmbGround.rgb * saturate(0.4 - n.z * 0.6) * 0.9;
}
else if (kind == 18)
{
	// ---- what grows down there. C.g: 0 at the root, 1 at the tip. E.x: how it shines at night
	float4 some = Noise3.SampleLevel(Noise3Sampler, P * 0.60, 0);
	Base = paint * lerp(0.42, 1.10, C.g) * (0.75 + 0.5 * some.r); Rough = 0.62; Spec = 0.35;
	Nrm = normalize(n + (some.rgb - 0.5) * 0.5 * mid);
	float run = pow(0.5 + 0.5 * sin(Tm * 1.25 - C.g * 5.5 + P.x * 0.35 + P.y * 0.27), 3.0);
	glow = Base * (AmbSky.rgb * 0.20 + SunCol.rgb * through * 0.5) + paint * E.x * night * (C.g * C.g * 0.75 + run * 0.75 + 0.10) + paint * E.x * C.g * 0.06;
}
else if (kind == 19)
{
	// ---- glass, and behind it somebody has left the light on. Paint: the light, E.x: how much of it
	Base = 0.02 + paint * 0.04; Rough = 0.06; Spec = 0.85; Metal = 0.0;
	float rib = max(R.Band(frac(A.x) , 0.0, 0.035), R.Band(frac(A.y), 0.0, 0.035));
	Base = lerp(Base, 0.35, rib); Rough = lerp(Rough, 0.45, rib);
	glow = (paint * E.x * (0.10 + 0.75 * night) * (0.55 + 0.45 * saturate(1.0 - n.z)) + lerp(float3(0.20, 0.45, 0.85), 1.0, 0.3) * f * (AmbSky.rgb * 0.8 + SunCol.rgb * 0.05)) * (1.0 - rib * 0.8);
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
	float dust = smoothstep(0.70, 0.92, n.z + (s - 0.5) * 0.5) * (place >= 2 && place <= 4 ? 0.45 : 0.75);
	Base = lerp(Base, place == 2 ? float3(0.075, 0.064, 0.060) : place == 3 ? float3(0.42, 0.40, 0.30) : place == 4 ? float3(0.28, 0.27, 0.26) : float3(0.82, 0.87, 0.95), dust); Rough = lerp(Rough, 0.85, dust);
	glow = Base * (AmbSky.rgb * 0.05 + night * 0.03);
}
// ---- inside of an iceberg the sun lies on the ground in pieces, and they wander with the hours
if (place == 1 && kind != 3)
{
	float pool = max(max(max(R.Pool(Hole0, P, SunDir.xyz), R.Pool(Hole1, P, SunDir.xyz)), max(R.Pool(Hole2, P, SunDir.xyz), R.Pool(Hole3, P, SunDir.xyz))),
		max(max(R.Pool(Hole4, P, SunDir.xyz), R.Pool(Hole5, P, SunDir.xyz)), max(R.Pool(Hole6, P, SunDir.xyz), R.Pool(Hole7, P, SunDir.xyz))));
	if (pool > 0.0) glow += (Base + 0.05) * (SunCol.rgb * float3(2.25, 1.25, 0.98) * 3.8 * (0.20 + 0.80 * saturate(dot(Nrm, SunDir.xyz))) + float3(0.05, 0.60, 0.32) * Race.w * 0.5) * pool;
}
// the masts beside the track. Where they are near, real lights take over
glow += Base * Lamps.rgb * LA * (Lamps.a > 0.0 ? smoothstep(Lamps.a * 0.72, Lamps.a, eye) : 1.0);
return max(glow, 0.0);