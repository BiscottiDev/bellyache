// Six kinds of melted ice next to or on top of each other. s: 0..1 through the drink, C.a: how much of it is this kind. Colours come in as light, go out as seen
struct FMix
{
	float3 See(float3 c) { return pow(max(c, 0.0), 1.0 / 2.2); }
	float3 At(float s, float soft, float4 A, float4 B, float4 C, float4 D, float4 E, float4 G)
	{
		float3 c = A.rgb;
		float at = A.a;
		if (B.a > 0.001) { c = lerp(c, B.rgb, A.a > 0.001 ? smoothstep(at - soft, at + soft, s) : 1.0); at += B.a; }
		if (C.a > 0.001) { c = lerp(c, C.rgb, at > 0.001 + C.a * 0.0 ? smoothstep(at - soft, at + soft, s) : 1.0); at += C.a; }
		if (D.a > 0.001) { c = lerp(c, D.rgb, at > 0.001 ? smoothstep(at - soft, at + soft, s) : 1.0); at += D.a; }
		if (E.a > 0.001) { c = lerp(c, E.rgb, at > 0.001 ? smoothstep(at - soft, at + soft, s) : 1.0); at += E.a; }
		if (G.a > 0.001) { c = lerp(c, G.rgb, at > 0.001 ? smoothstep(at - soft, at + soft, s) : 1.0); }
		return See(c);
	}
	float4 Over(float4 t, float4 u) { float a = t.a + u.a * (1.0 - t.a); return float4((t.rgb * t.a + u.rgb * u.a * (1.0 - t.a)) / max(a, 1e-4), a); }
	float Box(float2 p, float2 h, float r) { float2 q = abs(p) - h + r; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
	float2 Rnd(float2 p) { return frac(sin(float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)))) * 43758.5453); }
	/** Rising bubbles. k: how many */
	float Fizz(float2 p, float t, float cell, float k)
	{
		float sum = 0.0;
		for (int i = 0; i < 2; ++i)
		{
			float2 q = p / cell * (1.0 + i * 0.6) + float2(i * 0.37 + sin(p.y / cell * 0.7 + t) * 0.12, t * (0.55 + 0.3 * i)), id = floor(q), h = Rnd(id + i * 17.0);
			float2 f = frac(q) - 0.5 - (h - 0.5) * 0.5;
			float r = 0.07 + 0.13 * h.y, l = length(f);
			sum += step(h.x, k) * (smoothstep(r, r * 0.80, l) * 0.30 + smoothstep(r * 0.35, 0.0, abs(l - r * 0.85)) * 0.5 + smoothstep(r * 0.35, 0.0, length(f + r * 0.35)) * 0.9);
		}
		return sum;
	}
};
FMix Mx;
