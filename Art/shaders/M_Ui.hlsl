//! domain UI
//! model Unlit
//! blend Translucent
//! in P UV 0
//! in H UV 1
//! in G2 UV 3
//! in AB UV 4
//! in Col Colour
//! in ColA ColourAlpha
//! in Clock Time
//! param Glyphs texture /Game/Tip/Tex/T_glyphs_g mask
//! param Frost texture /Game/Tip/Tex/T_frost_m mask
//! param Noise texture /Game/Tip/Tex/T_noise3 volume
//! out Op float Opacity
// Every shape of the interface: one quad each, all in one draw. Kinds and packing are in UI/TipPaint.cpp.
struct FUi
{
	float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
	float4 Over(float4 t, float4 u) { float a = t.a + u.a * (1 - t.a); return float4((t.rgb * t.a + u.rgb * u.a * (1 - t.a)) / max(a, 1e-4), a); }
	float Box(float2 p, float2 h, float r) { float2 q = abs(p) - h + r; return length(max(q, 0)) + min(max(q.x, q.y), 0) - r; }
	/** Middle direction and half width in radians, 0 is up, clockwise */
	float Arc(float2 p, float mid, float span, float r, float t, out float along)
	{
		float2 d = float2(sin(mid), -cos(mid)), s = float2(cos(mid), sin(mid));
		float u = dot(p, d), v = dot(p, s), a = atan2(v, u);
		along = saturate(a / max(2 * span, 1e-4) + 0.5);
		if (abs(a) <= span || span >= 3.1415) return abs(length(p) - r) - t * 0.5;
		return length(float2(abs(v), u) - r * float2(sin(span), cos(span))) - t * 0.5;
	}
	float Pie(float2 p, float mid, float span, float r)
	{
		float2 d = float2(sin(mid), -cos(mid)), s = float2(cos(mid), sin(mid));
		float2 q = float2(abs(dot(p, s)), dot(p, d)), c = float2(sin(span), cos(span));
		float l = length(q) - r, m = length(q - c * clamp(dot(q, c), 0, r));
		return span >= 3.1415 ? l : max(l, m * sign(c.y * q.x - c.x * q.y));
	}
};
FUi U;
float a = round(AB.x), b = round(AB.y);
float Kind = floor(a / 4096), Rad = (a - Kind * 4096) / 8, Edge = floor(b / 1024) / 8, Soft = (b - floor(b / 1024) * 1024) / 4;
float2 g = round(G2);
float4 C2 = float4(floor(g.x / 256), fmod(g.x, 256), floor(g.y / 256), fmod(g.y, 256)) / 255;
float4 C1 = float4(pow(max(Col.rgb, 0), 1 / 2.2), ColA);
float W = max(length(ddx(P)), 1e-5);
float4 O = 0;

if (Kind < 2.5)                                   // 0 box with an edge, 1 fades from top to bottom, 2 from left to right
{
	float d = U.Box(P, H, min(Rad, min(H.x, H.y)));
	float In = Soft > 0 ? pow(1 - smoothstep(-Soft, Soft, d), 1.6) : saturate(0.5 - d / W);
	float4 F = C1;
	if (Kind > 0.5)
	{
		float k = saturate((Kind > 1.5 ? P.x / H.x : P.y / H.y) * 0.5 + 0.5);
		F = lerp(C1, C2, k);
	}
	F.a *= In;
	if (Edge > 0 && Kind < 0.5)
	{
		float e = saturate(0.5 - d / W) * saturate(0.5 + (d + Edge) / W);
		F = U.Over(float4(C2.rgb, C2.a * e), F);
	}
	O = F;
}
else if (Kind < 4.5)                              // 3 arc, 4 arc from one colour to the other
{
	float k;
	float d = U.Arc(P, H.x, H.y, Rad, Edge, k);
	O = Kind > 3.5 ? lerp(C1, C2, k) : C1;
	O.a *= Soft > 0 ? pow(1 - smoothstep(-Soft, Soft, d), 1.6) : saturate(0.5 - d / W);
}
else if (Kind < 5.5)                              // 5 a piece of a pie
{
	O = C1;
	O.a *= saturate(0.5 - U.Pie(P, H.x, H.y, Rad) / W);
}
else if (Kind < 6.5)                              // 6 a symbol, P is the place on the sheet
{
	float w = max(length(ddx(P * 16 * 28)), 1e-5);
	float d = (0.5 - Texture2DSample(Glyphs, GlyphsSampler, P).r) * 7.0 - Rad * 0.1;
	O = float4(C1.rgb, C1.a * saturate(0.5 - d / w));
	if (Edge > 0) O = U.Over(O, float4(C2.rgb, C2.a * saturate(0.5 - (d - Edge) / w)));
	if (Soft > 0) O = U.Over(O, float4(C2.rgb, C2.a * pow(1 - smoothstep(0, min(Soft, 2.4), d), 2)));
}
else if (Kind < 8.5)                              // 7 a pane of glass that freezes into view, 8 the same melting away
{
	float r = min(Rad, min(H.x, H.y)), d = U.Box(P, H, r), In = saturate(0.5 - d / W), Go = Soft / 255.75, Rest = Edge / 31.875;
	float2 q = abs(P) - H + r, n = q.x > 0 && q.y > 0 ? normalize(q) * sign(P) : (q.x > q.y ? float2(sign(P.x), 0) : float2(0, sign(P.y)));
	float S = clamp(min(H.x, H.y) * 2.6, 110, 340);
	// frost grows in from the four sides, the picture is laid along every one of them
	float2 fr = float2(9, 0);
	float4 Sides = float4(P.y + H.y, H.y - P.y, P.x + H.x, H.x - P.x);
	for (int i = 0; i < 4; ++i)
	{
		float Deep = Sides[i], Along = i < 2 ? P.x + H.x : P.y + H.y;
		float2 uv = float2(Along / S + i * 0.37 + 0.11, clamp(Deep / S, 0.002, 0.47));
		uv.x = abs(frac(uv.x * 0.5) * 2 - 1);
		if (i == 1) uv.y = 1 - uv.y;
		float3 t = Texture2DSampleLevel(Frost, FrostSampler, i < 2 ? uv : (i == 2 ? uv.yx : float2(1 - uv.y, uv.x)), 0).rgb;
		fr = float2(min(fr.x, t.r + saturate(Deep / S - 0.33) * 2), max(fr.y, t.g * saturate(1.6 - Deep / S * 3.4)));
	}
	float lit = dot(n, normalize(float2(-0.45, -0.9)));
	float2 v = P / H;
	// far away from the sides of a large pane it closes like a hole in the ice
	float inside = smoothstep(0.24, 0.47, min(min(Sides.x, Sides.y), min(Sides.z, Sides.w)) / S);
	if (inside > 0)
	{
		float n1 = Texture3DSampleLevel(Noise, NoiseSampler, float3(P / 760, 0.13), 0).r, n2 = Texture3DSampleLevel(Noise, NoiseSampler, float3(P / 210, 0.57), 0).r;
		float spikes = abs(frac(atan2(P.y * 1.3, P.x) * 5.2 + n1 * 5.0) * 2 - 1);
		fr.x = lerp(fr.x, 0.55 + 1.35 * saturate(1 - length(v)) + 0.75 * (n1 - 0.5) + 0.35 * (n2 - 0.5) + 0.22 * spikes * saturate(length(v) * 2), inside);
	}
	float4 F = C1;
	F.rgb += 0.035 * (1 - v.y) + C2.rgb * (0.10 * exp(d / 16) + 0.05 * exp(d / 60));
	float band = (P.x * 0.55 + P.y) / 900 + 0.31;                                        // long pale reflections
	F.rgb += 0.020 * (smoothstep(0.02, 0.0, abs(frac(band) - 0.5) - 0.07) + 0.6 * smoothstep(0.02, 0.0, abs(frac(band) - 0.66) - 0.02));
	F.rgb += (U.Hash(floor(P / W)) - 0.5) * 0.012;                                        // no bands in dark colours
	float rim = saturate(0.5 + (d + 1.4) / W) * (0.20 + 0.80 * saturate(lit) + 0.25 * saturate(-lit));
	F = U.Over(float4(lerp(C2.rgb, 1, 0.35), C2.a * rim), F);
	// what stays of the frost: a little, in the corners
	float2 c = saturate(1 - (H - abs(P)) / (S * 0.55));
	float keep = fr.y * Rest * (0.85 * smoothstep(0.12, 0.9, c.x * c.y) + 0.10 * smoothstep(0.8, 1.0, max(c.x, c.y)));
	if (Kind < 7.5)
	{
		float grown = smoothstep(Go * 2.6, Go * 2.6 - 0.16, fr.x + 0.02), clearing = smoothstep(0.42, 1.0, Go);
		float ice = (0.30 + 0.70 * fr.y) * grown * (1 - clearing * smoothstep(0.0, 0.3, clearing * 1.35 - (1 - max(abs(v.x), abs(v.y)))  * 0.2));
		F.a *= saturate(grown * 1.2);
		F = U.Over(float4(0.86, 0.95, 1.0, saturate(max(ice * 0.62, keep * 0.55))), F);
		F.a *= saturate(Go * 12);
	}
	else
	{
		// the lower edge of what is gone runs down in tongues
		float x = P.x / 26, i = floor(x), f = frac(x);
		float k = lerp(U.Hash(float2(i, 3)), U.Hash(float2(i + 1, 3)), f * f * (3 - 2 * f)) * 0.7 + 0.3 * U.Hash(float2(floor(P.x / 9), 7));
		float y = (P.y + H.y) / (2 * H.y), front = Go * 1.75 - k * 0.7;
		float left = smoothstep(front - 0.01, front + 0.05, y);
		F = U.Over(float4(0.86, 0.95, 1.0, keep * 0.55), F);
		F = U.Over(float4(0.80, 0.93, 1.0, 0.7 * smoothstep(0.09, 0.0, abs(y - front - 0.03))), F);
		F.a *= left * (1 - Go * 0.6);
	}
	F.a *= In;
	O = F;
}
else if (Kind < 9.5)                              // 9 a light that runs across, Edge/31.875 is how far
{
	float d = U.Box(P, H, min(Rad, min(H.x, H.y))), k = Edge / 31.875, w = max(Soft, 8);
	float s = P.x + P.y * 0.45, c = lerp(-H.x - H.y - w, H.x + H.y + w, k);
	O = float4(C1.rgb, C1.a * saturate(0.5 - d / W) * exp(-pow((s - c) / w, 2)));
}
else if (Kind < 10.5)                             // 10 paper: Edge > 0 is torn off at the bottom
{
	float2 h = H, p = P;
	float tear = Edge > 0 ? Edge * (U.Hash(float2(floor(P.x / 3.1), 1)) * 0.5 + 0.5 * abs(frac(P.x / 13.0) * 2 - 1)) : 0;
	float d = max(U.Box(p, h, Rad), P.y - H.y + tear);
	float2 uv = P / 330;
	float n = Texture3DSample(Noise, NoiseSampler, float3(uv, 0.31)).r, n2 = Texture3DSample(Noise, NoiseSampler, float3(uv * 6.1, 0.77)).r;
	float4 F = C1;
	F.rgb *= 0.955 + 0.055 * n + 0.05 * (n2 - 0.5) + 0.02 * (U.Hash(floor(P / max(W, 0.7))) - 0.5);
	F.rgb = lerp(F.rgb, C2.rgb, C2.a * (0.75 * exp(d / 9) + 0.35 * exp(d / 46)));
	F.rgb += 0.05 * saturate(0.5 + (d + 1.0) / W) * saturate(-P.y / H.y);
	F.a *= saturate(0.5 - d / W);
	O = F;
}
else if (Kind < 11.5)                             // 11 slanted stripes, Soft is their width
{
	float d = U.Box(P, H, min(Rad, min(H.x, H.y))), w = max(Soft, 2);
	float s = abs(frac((P.x + P.y - Clock * Edge * 8) / (2 * w)) - 0.5) * 2 * w - w * 0.5;
	O = lerp(C1, C2, saturate(0.5 - s / W * 0.7));
	O.a *= saturate(0.5 - d / W);
}
else if (Kind < 12.5)                             // 12 a soft patch of light or shade
{
	float d = length(P / H);
	O = float4(C1.rgb, C1.a * saturate(exp(-d * d * 3.4) - 0.0334) / 0.9666);
}
else if (Kind < 13.5)                             // 13 a ring of dashes, Soft is their number
{
	float k = atan2(P.x, -P.y) / 6.2831853 + 0.5, n = max(Soft * 4, 2), L = length(P);
	float along = (abs(frac(k * n + H.x) - 0.5) - H.y) / n * 6.2831853 * Rad;
	float2 q = float2(along, abs(L - Rad) - Edge * 0.5);
	O = float4(C1.rgb, C1.a * saturate(0.5 - max(q.x, q.y) / W));
}
else if (Kind < 14.5)                             // 14 water in a vessel: Edge/31.875 full, C2 the light on top
{
	float d = U.Box(P, H, min(Rad, min(H.x, H.y))), k = Edge / 31.875;
	float y = P.y - lerp(H.y, -H.y, k) + min(H.y * 0.10, 2.6) * (sin(P.x / 9 + Clock * 2.1) + 0.6 * sin(P.x / 5.3 - Clock * 2.9)) * saturate(k * 8) * saturate((1 - k) * 8);
	O = lerp(C1, float4(C1.rgb * 0.62, C1.a), saturate(y / (2 * H.y)));
	O = U.Over(float4(C2.rgb, C2.a * smoothstep(2.2, 0.2, abs(y - 0.8))), O);
	O.a *= saturate(0.5 + y / W) * saturate(0.5 - d / W);
}
else                                              // 15 rays of light around a point, wandering slowly
{
	float L = length(P) / max(Rad, 1), k = atan2(P.x, -P.y), t = Clock * 0.16;
	float r = (0.5 + 0.5 * sin(k * 7 + t * 2.1 + 1.3 * sin(k * 2 - t))) * 0.6 + (0.5 + 0.5 * sin(k * 11 - t * 2.9 + sin(k * 3 + t))) * 0.4;
	O = float4(lerp(C1.rgb, 1, 0.30 * exp(-L * L * 9)), C1.a * (pow(r, 2.4) * smoothstep(1.0, 0.2, L) * smoothstep(0.0, 0.3, L) + 0.5 * saturate(exp(-L * L * 6) - 0.003)));
}
Op = saturate(O.a);
return pow(max(O.rgb, 0), 2.2);
