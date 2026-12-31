//! model DefaultLit
//! flags worldnormal
//! in N VertexNormal
//! in V View
//! in C Colour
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
//! param IceN texture /Game/Tip/Tex/T_ice_n mask
//! param IceM texture /Game/Tip/Tex/T_ice_m mask
//! param SnowN texture /Game/Tip/Tex/T_snow_n mask
//! param SnowM texture /Game/Tip/Tex/T_snow_m mask
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Signs texture /Game/Tip/Tex/T_race colour
//! global SunDir SunCol AmbSky AmbGround
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Metal float Metallic
//! out Spec float Specular
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// Everything a circuit is made of, one kind per triangle (C.r, see EBellyLook). C.g: light or height of the thing, C.b: near a barrier.
// Live: x -, y how much of the accent colour, z how bright lamps are, w how many of the numbered lamps burn.
// Race: x speed of the one who looks (m/s), y how strong the racing line is drawn, z how dark the day is
struct FRace
{
	FTip T;
	/** 1 inside a stripe that is half as wide as its period, soft over one pixel */
	float Stripe(float x) { float w = max(fwidth(x), 1e-4); return saturate((0.25 - abs(frac(x) - 0.5)) / w + 0.5); }
	/** 1 between two values */
	float Band(float x, float a, float b) { float w = max(fwidth(x), 1e-4); return saturate((x - a) / w + 0.5) * saturate((b - x) / w + 0.5); }
};
FRace R;
float3 P = WSDemote(WP) * 0.01, n = normalize(N), v = normalize(V);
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
	float3 im = IceM.Sample(IceMSampler, float2(u / 6.0, way / 12.0)).rgb;
	float2 bump = IceN.Sample(IceNSampler, float2(u / 3.0, way / 8.0)).rg - 0.5;
	float groove = exp(-off * off * 0.42) * lap;
	float3 ice = lerp(Top.rgb, Deep.rgb, saturate(0.30 + (patches.r - 0.5) * 1.1 + groove * 0.30));
	Base = ice * ice * float3(0.80, 0.86, 0.92);
	// scratches of ten thousand bellies, all of them going the same way
	float scratch = smoothstep(0.56, 0.74, lines_.r) * 0.55 + smoothstep(0.60, 0.80, fine_.r) * 0.45 * mid;
	float frost = smoothstep(0.50, 0.74, patches.r * 0.75 + small.r * 0.25) * 0.42 * (1.0 - groove * 0.75);
	// loose snow collects at the edges, and never in a straight line
	float edge = smoothstep(1.35 + small.r * 1.3, 0.10, side);
	float white = saturate(frost + edge * 0.85 + scratch * (0.20 + groove * 0.16) + im.r * 0.30 * mid);
	Base = lerp(Base, lerp(Top.rgb, 1.0, 0.62) * 0.84, white);
	Rough = lerp(lerp(0.13, 0.055, groove), 0.60, saturate(white * 1.1));
	Nrm = normalize(n + float3(bump * 0.16 * near + (small.rg - 0.5) * 0.07 * mid, 0.0));
	glow = ice * ice * (AmbSky.rgb * 0.26 + SunCol.rgb * (wrap * 0.13 + through * 0.45)) * 0.8 * (1.0 - white * 0.7);
	// ribs across the way: this is how one sees how fast it is
	float rib = R.Band(frac(way / 8.0) * 8.0, 0.0, 0.16) * 0.30;
	Base = lerp(Base, lerp(Top.rgb, 1.0, 0.8) * 0.85, rib * (1.0 - edge));
	// ---- paint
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
		float w = frac(way / 4.0) * 4.0 + abs(off) * 0.85, a = R.Band(w, 0.9, 2.1) * R.Band(abs(off), -1.0, 0.62) * step(2.0, abs(s)) * Race.y;
		float r = Race.x / max(D.x, 6.0);
		float3 c = lerp(float3(0.03, 0.42, 0.95), float3(1.0, 0.62, 0.02), smoothstep(0.90, 0.99, r));
		c = lerp(c, float3(1.0, 0.03, 0.01), smoothstep(1.00, 1.10, r));
		Base = lerp(Base, c * 0.75, a * 0.80); glow = lerp(glow, c * (0.20 + 0.25 * night), a * 0.8);
	}
	Occ = 1.0 - 0.55 * exp(-max(side, 0.0) * 1.5) * saturate(C.b * 1.3);
	glow += lerp(Top.rgb, 1.0, 0.5) * AmbSky.rgb * f * 0.10;
}
else if (kind == 1)
{
	// ---- snow, and rock where it is too steep for it
	float4 big = Noise3.SampleLevel(Noise3Sampler, P * 0.0061, 0), some = Noise3.SampleLevel(Noise3Sampler, P * 0.037, 0);
	float3 sm = SnowM.Sample(SnowMSampler, P.xy * 0.19).rgb, s1 = SnowN.Sample(SnowNSampler, P.xy * 0.19).rgb - 0.5, s2 = SnowN.Sample(SnowNSampler, P.yx * 0.031 + 0.3).rgb - 0.5;
	float steep = n.z + (some.r - 0.5) * 0.34 + (big.r - 0.5) * 0.20;
	float rock = smoothstep(0.72, 0.60, steep) * step(0.9, C.g);
	float3 snow = float3(0.84, 0.89, 0.96) * (0.88 + 0.16 * sm.r) * (0.90 + 0.14 * some.g);
	// hollows are blue
	snow *= lerp(1.0, float3(0.74, 0.88, 1.03), saturate((0.55 - some.r) * 1.6 + (0.5 - big.g) * 0.5));
	float layer = Noise3.SampleLevel(Noise3Sampler, float3(P.xy * 0.012, P.z * 0.11), 0).r;
	float3 stone = lerp(float3(0.045, 0.052, 0.068), float3(0.17, 0.18, 0.20), saturate(layer * 1.5 - 0.2)) * (0.75 + 0.5 * some.g);
	Base = lerp(snow, stone, rock) * lerp(0.55, 1.0, C.g);
	Rough = lerp(0.86, 0.72, rock); Spec = lerp(0.24, 0.35, rock);
	Nrm = normalize(n + float3(s1.xy * 0.75 * mid + s2.xy * 0.9, 0.0) * (1.0 - rock * 0.5) + (some.rgb - 0.5) * rock * 0.9);
	// where the sea licks at it
	float shore = smoothstep(2.4, 0.5, P.z + (some.r - 0.5) * 1.8) * step(0.9, C.g);
	Base = lerp(Base, lerp(Top.rgb, Deep.rgb, 0.55) * 0.55, shore); Rough = lerp(Rough, 0.16, shore);
	glow = float3(0.60, 0.74, 0.96) * AmbSky.rgb * 0.30 * (1.0 - rock * 0.9) * (1.0 - shore * 0.6) * C.g;
	Occ = lerp(0.55, 1.0, C.g);
	float spark = step(0.988, R.T.Hash1(floor(P * 48.0))) * near * (1.0 - rock);
	glow += spark * SunCol.rgb * pow(saturate(dot(reflect(-v, n), SunDir.xyz) * 0.5 + 0.5), 6.0) * 1.4;
}
else if (kind == 2)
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
return max(glow, 0.0);