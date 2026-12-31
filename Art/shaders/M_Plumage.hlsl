//! model Cloth
//! flags skeletal worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in C Colour
//! in AO ColourAlpha
//! in A UV 0
//! in B UV 1
//! in F UV 2
//! param Tint vector 0.10,0.14,0.22,0 [prim 0]
//! param Scarf vector 0.75,0.16,0.08,0 [prim 4]
//! param More vector 0.5,0,0,1 [prim 8]
//! global Weather SunDir
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Fuzz float3 Subsurface
//! out Cloth float Custom0
//! out Occ float Occlusion
//! out Spec float Specular
//! out Nrm float3 Normal
#include "common.hlsl"
// Tint.a wetness, Scarf.a snow, More: pupil, flash, frost, light that reaches it
float3 r = float3(A, B.x);
float region = B.y;
float3 n = normalize(N);
float3 P = WSDemote(WP);
float px = max(length(ddx(P)), length(ddy(P)));                 // size of a pixel on the penguin, cm
// tufts, and the hairs of a feather: nothing that is smaller than a pixel
float near = sat(1.5 - px * 1.8), fine = sat(1.6 - px * 20.0);

float3 back = Tint.rgb;
float3 dark = back * 0.36;
float3 white = float3(0.86, 0.845, 0.80);
float ay = abs(r.y);
float ang = degrees(atan2(ay, r.x + 0.03));
float grain = T.Noise(r * float3(55, 55, 34)) - 0.5;
float3 c = back;
float belly = 0.0, edge = 0.0;
float mask = 0.0;                                                 // the white face
float2 uv = float2(ang * 0.0048, r.z);                            // metres around and up, for the feathers

if (region < 0.5)
{
	// a round white front, and a white face like a heart: one lobe around each eye, one below them. The scarf hides where they meet
	float blur = 0.012 + px * 0.004;
	float d = (1.0 - length(float2(ay / 0.238, (r.z - 0.36) / 0.36))) * 0.24 + grain * 0.010;
	belly = smoothstep(-blur, blur, d) * smoothstep(0.0, 0.04, r.x) * (1.0 - smoothstep(0.69, 0.72, r.z));
	float brow = (1.0 - length((float2(ay, r.z) - float2(0.086, 0.897)) / float2(0.122, 0.116))) * 0.115;
	float jowl = (1.0 - length((float2(ay, r.z) - float2(0.0, 0.795)) / float2(0.176, 0.128))) * 0.14;
	float k = sat(0.5 + (brow - jowl) / 0.05);                        // the lobes flow into each other
	float f = lerp(jowl, brow, k) + 0.025 * k * (1.0 - k) + grain * 0.007;
	mask = smoothstep(-blur, blur, f) * smoothstep(0.02, 0.06, r.x) * smoothstep(0.68, 0.71, r.z);
	edge = max(smoothstep(0.05, 0.0, abs(d + 0.02)) * (1.0 - belly) * (1.0 - smoothstep(0.66, 0.70, r.z)), smoothstep(0.045, 0.0, abs(f + 0.018)) * (1.0 - mask) * smoothstep(0.70, 0.74, r.z) * step(0.0, r.x));
	c = lerp(back * lerp(0.92, 1.10, smoothstep(0.10, 1.05, r.z)), dark, edge * 0.30);
	float3 front = white * lerp(0.90, 1.0, smoothstep(0.03, 0.24, r.z));
	c = lerp(c, front, max(belly, mask));
	// rosy cheeks
	float blush = smoothstep(1.0, 0.25, length((float2(ay, r.z) - float2(0.168, 0.815)) / float2(0.052, 0.036))) * smoothstep(0.05, 0.12, r.x);
	c = lerp(c, float3(0.93, 0.36, 0.30), blush * 0.72);
	belly = max(belly, mask);
	// flippers: dark outside, white inside, a pale line along the back edge
	float on = smoothstep(0.10, 0.26, F.x);
	float inner = smoothstep(-0.10, -0.38, F.y + grain * 0.25);
	float3 wing = lerp(back * lerp(1.0, 0.72, F.x), white * 0.96, inner);
	wing = lerp(wing, dark, smoothstep(0.0, 0.25, 0.25 - abs(F.y + 0.22)) * 0.25 * (1.0 - inner));
	c = lerp(c, wing, on);
	belly = lerp(belly, inner, on);
	uv = lerp(uv, float2(r.x * 1.0, F.x * 0.5), on);
}
else if (region < 6.5) c = lerp(float3(0.035, 0.025, 0.030), white * float3(0.95, 0.88, 0.85), smoothstep(0.05, 0.14, F.x));   // lids, with a line of lashes along the edge
else if (region < 8.5)
{
	// first-person flippers: r.x runs along, r.y across, r.z through
	float inner = smoothstep(0.004, -0.007, r.z + grain * 0.004);
	c = lerp(back * lerp(1.0, 0.70, sat(r.x * 2.2)), white * 0.93, inner);
	c = lerp(c, dark, smoothstep(0.012, 0.0, abs(r.z + 0.002)) * 0.25 * (1.0 - inner));
	belly = inner;
	uv = float2(r.y, r.x) * 0.72;
}
else c = white * 0.90;                                            // the rim of the eye

// small overlapping feathers
float height = -0.3;
if (region < 0.5 || region > 7.5 && region < 8.5)
{
	// down rather than feathers: large soft tufts that only just show, so that the shapes stay calm
	float2 g = uv / float2(0.030, 0.034);
	float row = floor(g.y);
	float tint = 0.0;
	// each one rises softly out of those below it and ends inside its own cell: a step in height would show up as a dotted seam
	float soft = 0.20 + min(px, 0.3) * 2.2;
	[unroll] for (int k = 0; k < 3; ++k)
	{
		float y = row + k;
		float x = g.x + 0.5 * fmod(abs(y), 2.0) + 0.13 * sin(y * 2.4);
		float2 cell = float2(floor(x), y);
		float2 o = float2(frac(x) - 0.5, g.y - y);
		float2 h = T.Hash2(cell);
		float len = o.y + 1.70 + (h.x - 0.5) * 0.50;                      // 0 at the root, 1.8 at the tip
		float tip = 1.0 - length(float2(o.x * 2.16 + (h.y - 0.5) * 0.12, max(0.0, 0.95 - len) * 0.85));
		float up = tip * 0.40 - o.y * 0.27 + 0.03 * smoothstep(0.07, 0.0, abs(o.x));      // they lie like roof tiles, so nothing jumps from row to row
		float over = smoothstep(0.0, soft, tip) * smoothstep(-0.06, 0.06, up - height);
		height = lerp(height, up, over);
		tint = lerp(tint, h.y - 0.5, over);
	}
	float barb = T.Noise(float3(uv.x * 900.0, uv.y * 210.0, 3.0)) - 0.5;
	c *= 1.0 + (tint * 0.05 + (height - 0.46) * 0.05 + barb * fine * 0.10) * near * (1.0 - belly * 0.60);
	n = T.Bump(n, P, (height * 0.030 + barb * fine * 0.010) * near * (1.0 - belly * 0.60), 1.0);
}
c *= 0.93 + 0.14 * T.Noise(r * 9.0 + 3.0);

float wet = sat(Tint.a);
float snow = sat(Scarf.a) * smoothstep(0.15, 0.75, normalize(N).z + (T.Noise(r * 42.0) - 0.5) * 0.9 - (1.0 - sat(Scarf.a)) * 0.5);
c = lerp(c, T.Luma(c) * float3(0.92, 0.97, 1.0) * lerp(0.62, 1.0, belly) + c * 0.12, wet * 0.10);
c *= lerp(1.0, 0.55, wet * (1.0 - belly * 0.4));
c = lerp(c, float3(0.90, 0.94, 0.98), snow);
c = lerp(c, float3(0.60, 0.80, 0.92) * (0.6 + 0.4 * T.Noise(r * 30.0)), More.z * 0.72);
Base = c;
Rough = lerp(lerp(0.78, 0.34, wet), 0.85, snow);
Spec = lerp(0.32, 0.6, wet);
Fuzz = lerp(c * 0.45 + float3(0.010, 0.013, 0.018), c * 0.2, wet);
Cloth = lerp(0.70, 0.10, wet) * (1.0 - More.z);
Occ = AO * More.a;
Nrm = n;
if (View.UnlitViewmodeMask > 0.5) { Base *= T.Shape(Nrm, SunDir.xyz); }
return float3(1.0, 0.92, 0.80) * More.y * 0.8;
