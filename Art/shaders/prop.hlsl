// What props are made of. Needs: Base colour C (sRGB), AO, uv U (metres), K = kind + wear, R roughness, M metalness, N, P, px (size of a pixel in metres)
struct FStuff { float3 Base; float Rough; float Metal; float3 N; float Sheen; };
struct FProps
{
	FTip T;
	float Bands(float x, float w) { return smoothstep(w, 0.0, abs(frac(x) - 0.5)); }
	FStuff Make(float3 C, float AO, float2 U, float K, float R, float M, float3 N, float3 P, float px)
	{
		FStuff o;
		int kind = (int)floor(K + 0.002);
		float edge = saturate(frac(K + 0.002) / 0.9);
		float3 c = T.Srgb(C);
		float fine = saturate(1.6 - px * 900.0), mid = saturate(1.6 - px * 160.0);        // detail that would only flicker is left out
		float3 q = float3(U, kind * 7.3);
		float big = T.Fbm(q * 5.0), small = T.Noise(q * 90.0);
		float h = 0.0, dirt = saturate((0.62 - AO) * 1.5) * (0.55 + 0.9 * big);
		o.Rough = R; o.Metal = M; o.Sheen = 0.0;
		if (kind == 0)
		{
			// paint: hardly noticeable waves, chips on the edges
			c *= 0.95 + 0.10 * big;
			float chip = smoothstep(0.52, 0.66, edge * 0.95 + (T.Noise(q * 130.0) - 0.5) * 0.55 + (big - 0.5) * 0.8);
			c = lerp(c, lerp(c * 0.45, float3(0.42, 0.40, 0.38), 0.55), chip * 0.75);
			o.Rough = lerp(R + (big - 0.5) * 0.10, 0.62, chip);
			h = T.Noise(q * 210.0) * 0.000012 * fine - chip * 0.0002;                  // enamel flows out smoothly: only a hint of it
			c = lerp(c, c * float3(0.42, 0.37, 0.33), dirt * 0.55);
		}
		else if (kind == 1)
		{
			// wood: v runs along the grain
			float2 g = U + (T.Noise(float3(U * float2(9.0, 1.4), 3.0)) - 0.5) * float2(0.035, 0.0);
			float ring = T.Noise(float3(g.x * 46.0, g.y * 1.6, 1.0)) * 0.6 + T.Noise(float3(g.x * 120.0, g.y * 3.0, 2.0)) * 0.4;
			float pore = T.Noise(float3(g.x * 700.0, g.y * 22.0, 5.0));
			c *= lerp(0.62, 1.20, ring) * (0.90 + 0.20 * big);
			c = lerp(c, c * 0.62, smoothstep(0.62, 0.86, pore) * 0.7 * mid);
			c = lerp(c, lerp(c, float3(0.62, 0.52, 0.40), 0.5), edge * 0.55);
			h = (ring * 0.0004 + pore * 0.00016 * mid) * mid;
			o.Rough = R + (0.5 - ring) * 0.18;
			c = lerp(c, c * 0.45, dirt * 0.6);
		}
		else if (kind == 2)
		{
			// metal: brushed around, darker in its corners, polished where hands and boots go
			float brush = T.Noise(float3(U.x * 14.0, U.y * 900.0, 4.0));
			float stain = smoothstep(0.42, 0.75, T.Fbm(q * 11.0 + 3.0));
			c *= 0.93 + 0.14 * lerp(0.5, brush, fine);
			c = lerp(c, c * float3(0.55, 0.50, 0.46), saturate(stain * 0.45 + dirt * 0.9));
			c = lerp(c, c * 1.25 + 0.03, edge * 0.7);
			o.Rough = clamp(R + stain * 0.16 + dirt * 0.25 - edge * 0.10 + (brush - 0.5) * 0.08 * fine, 0.08, 0.95);
			h = brush * 0.00003 * fine;
		}
		else if (kind == 3) { c *= 0.94 + 0.12 * small; h = small * 0.0001 * fine; c = lerp(c, c * 1.5 + 0.015, edge * 0.5); o.Rough = R + (big - 0.5) * 0.12; }
		else if (kind == 4)
		{
			// woven cloth
			float2 w = U * 620.0;
			float over = step(0.5, frac((floor(w.x) + floor(w.y)) * 0.5));
			float2 f = abs(frac(w) - 0.5) * 2.0;
			float thread = lerp(1.0 - f.x * f.x, 1.0 - f.y * f.y, over);
			c *= lerp(1.0, 0.62 + 0.55 * thread, fine) * (0.90 + 0.20 * big);
			h = thread * 0.0004 * fine;
			o.Sheen = 0.5;
			c = lerp(c, c * 1.2 + 0.02, edge * 0.4);
		}
		else if (kind == 5) { float s = T.Fbm(q * 26.0); c *= 0.72 + 0.56 * s; h = s * 0.004 * mid; c = lerp(c, c * 1.35 + 0.02, edge * 0.6); c = lerp(c, c * 0.5, dirt * 0.6); }
		else if (kind == 6) { c *= 0.92 + 0.16 * big; h = T.Noise(q * 150.0) * 0.00025 * fine; o.Rough = R + (small - 0.5) * 0.10 * mid; }
		else if (kind == 8)
		{
			// rope: three strands
			float a = U.x * 75.0 + U.y * 55.0;
			float s = abs(frac(a) - 0.5) * 2.0;
			float strand = sqrt(saturate(1.0 - s * s));
			c *= lerp(0.85, 0.45 + 0.65 * strand, mid) * (0.85 + 0.30 * small);
			h = strand * 0.0035 * mid;
		}
		else if (kind == 9) { c *= 0.95 + 0.08 * T.Noise(q * float3(500.0, 90.0, 1.0)); o.Sheen = 0.2; }
		else if (kind == 10)
		{
			float s = T.Noise(q * 210.0) * 0.6 + T.Noise(q * 95.0) * 0.4;
			c *= 0.82 + 0.36 * s; h = s * 0.0005 * fine;
			c = lerp(c, c * 1.5 + 0.03, edge * 0.7); o.Rough = R + (0.5 - s) * 0.2;
			c = lerp(c, c * 0.5, dirt * 0.5);
		}
		else if (kind == 12) { float s = T.Noise(float3(U.x * 260.0, U.y * 40.0, 2.0)); c *= 0.75 + 0.5 * s; h = s * 0.0022 * mid; o.Sheen = 0.7; }
		o.Base = max(c, 0.0);
		o.N = h > 0.0 || kind != 7 ? T.Bump(N, P, h * 100.0, 1.0) : N;
		return o;
	}
};
FProps G;
