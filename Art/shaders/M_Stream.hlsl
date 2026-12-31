//! model Unlit
//! blend Premultiplied
//! flags twosided worldnormal nodepth
//! in WP World
//! in U UV
//! in Tm Time
//! in Sc SceneColour
//! in SD SceneDepth
//! in PD PixelDepth
//! in Face Side
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Way vector 100,0,0,5 [prim 0]
//! param Bend vector 0,0,0,30 [prim 4]
//! param ColA vector 1,0.8,0.5,0 [prim 8]
//! param ColB vector 1,0.4,0.1,1 [prim 12]
//! param From vector 0,0,0,0 [prim 16]
//! global SunDir SunCol AmbSky AmbGround Weather
//! out Op float Opacity
// From the muzzle to where it hits. Kinds as in ETipStream, behind the comma: how much it ends in the air.
// U: around, along (below 0 and above 1: the lids at both ends)
int kind = (int)(ColA.w + 0.5);
float3 W = Way.xyz * 0.01, d = normalize(Way.xyz), E = Parameters.WorldPosition_CamRelative - ResolvedView.TranslatedWorldCameraOrigin;
float3 s = normalize(cross(d, abs(d.z) > 0.95 ? float3(1, 0, 0) : float3(0, 0, 1))), t = cross(s, d);
float len = length(W), seed = From.x;
Op = 0.0;
{
	// Air, flames and beams are added up along the line of sight. That way they are also right from inside and from
	// behind the tool. Only the far wall counts, so every line of sight comes along once
	if (Face < 0.0) return 0.0;                                 // the body is turned inside out by the vertex part
	float R0 = max(Way.w * 0.01, 0.01), R1 = max(Bend.w * 0.01, 0.01), open = saturate(frac(ColA.w) * 2.5), far = length(E) * 0.01, up = saturate(U.y);
	float3 v = E / max(far * 100.0, 1e-3), Bn = Bend.xyz * 0.01, F0 = From.yzw * 0.01, X1 = WSDemote(WP) * 0.01, C = X1 - v * far, w = C - F0 - Bn * up * up;
	float s0 = dot(w, d), sv = dot(v, d), r0 = R0 * 1.3 + 0.02, k = (R1 - R0) * 1.3 / len, e0 = r0 + k * s0;
	// where it enters the cone
	float Aq = 1.0 - sv * sv * (1.0 + k * k), Bq = dot(w, v) - sv * (s0 + k * e0), Cq = dot(w, w) - s0 * s0 - e0 * e0, D = Bq * Bq - Aq * Cq, t0 = 0.0;
	if (abs(Aq) > 1e-5 && D > 0.0)
	{
		float q = sqrt(D), ra = (-Bq - q) / Aq, rb = (-Bq + q) / Aq;
		if (Aq > 0.0) t0 = ra; else if (far > max(ra, rb) - 0.02) t0 = max(ra, rb);
	}
	if (abs(sv) > 1e-4) t0 = max(t0, min(-s0 / sv, (len - s0) / sv));
	t0 = max(t0, 0.0);
	float t1 = min(far, far * SD / max(PD, 1.0));
	if (t1 <= t0) return 0.0;
	// more steps where it comes close to the middle line
	float3 wp = w - d * s0, vp = v - d * sv;
	float tc = clamp(-dot(wp, vp) / max(dot(vp, vp), 1e-5), t0, t1), uc = saturate((s0 + sv * tc) / len), rc = lerp(R0, R1, uc);
	float dd = max(length(wp + vp * tc), rc * 0.35) / sqrt(max(1.0 - sv * sv, 1e-4)), Aa = atan((t0 - tc) / dd), Ab = atan((t1 - tc) / dd);
	const int N = Weather.y > 0.75 ? 5 : Weather.y > 0.25 ? 8 : 12;
	float dither = InterleavedGradientNoise(Parameters.SvPosition.xy, View.StateFrameIndexMod8);
	// somebody who looks along it sees no more of it than somebody who looks from the side
	float even = min(1.0, 2.6 * max(lerp(R0, R1, saturate((s0 + sv * (t0 + t1) * 0.5) / len)), 0.04) / (t1 - t0));
	float speed = kind < 2 || kind == 3 || kind == 9 ? 9.0 : kind == 2 ? 13.0 : kind == 8 ? 10.0 : kind == 7 ? 0.35 : 16.0, slow = kind == 3 ? 0.55 : kind == 8 ? 0.62 : 1.0;
	bool air = kind < 4 || kind > 7;
	float3 toSun = float3(dot(SunDir.xyz, s), dot(SunDir.xyz, t), dot(SunDir.xyz, d));
	// fine threads would be missed by the steps: where it is closest to the middle
	float3 qc = wp + vp * tc, at = float3(dot(qc, s), dot(qc, t), s0 + sv * tc - Tm * speed);
	float m1 = Noise3.SampleLevel(Noise3Sampler, float3(at.xy * 0.42, frac(at.z * 0.42)) + seed, 0).r, m2 = Noise3.SampleLevel(Noise3Sampler, float3(at.xy * 1.15, frac(at.z * 1.15)) - seed, 0).r;
	float3 c = 0.0;
	float trans = 1.0, sum = 0.0, by = min(1.0, length(F0 - C) * 2.0);      // never right in front of the eye, unless it starts there
	for (int i = 0; i < N; ++i)
	{
		float g = tan(lerp(Aa, Ab, (i + dither) / N)), tt = tc + dd * g, sx = s0 + sv * tt, u = saturate(sx / len), r = lerp(R0, R1, u);
		float3 q = w + v * tt + Bn * (up * up - u * u);
		float2 p = float2(dot(q, s), dot(q, t));
		if (air) p -= float2(sin(u * len * 2.6 - Tm * 21.0), cos(u * len * 2.1 - Tm * 17.0)) * r * 0.13 * u;
		float rho2 = dot(p, p) / (r * r), body = saturate(1.0 - rho2);
		float part = dd * (1.0 + g * g) * (Ab - Aa) / N / max(r, 0.04) * even * smoothstep(0.05 * by, 0.28 * by, tt) * smoothstep(0.0, 0.10, sx);
		if (kind == 7)
		{
			// a lamp in the haze: brightest at the glass, soft on all sides, and dust drifting through it
			float shaft = exp(-rho2 * 3.2) * saturate(1.7 - rho2 * 1.3) * pow(1.0 - u, 1.15);
			c += lerp(ColA.rgb, ColB.rgb, u * 0.75) * shaft * 0.38 * part;
			continue;
		}
		if (kind > 3 && kind < 7)
		{
			float core = exp(-rho2 * 26.0), glow = exp(-rho2 * 4.2) * saturate(3.0 - rho2 * 2.0), beat = 0.5 + 0.5 * sin((sx * 1.3 - Tm * 7.0) * 6.2831853);
			part *= lerp(1.0, smoothstep(1.0, 0.30, u) * smoothstep(1.0, 0.75, u + (m1 - 0.5) * 0.35), open);
			float wire = smoothstep(0.050, 0.0, abs(m1 - 0.52)) * glow;
			if (kind == 4) c += (ColA.rgb * core * 3.6 + ColB.rgb * (glow * (0.55 + 0.4 * m2) + wire * 1.5 + pow(beat, 8.0) * glow * 0.7)) * part;
			else if (kind == 5) c += (ColA.rgb * core * 2.6 + ColB.rgb * glow * (0.75 + 0.35 * m2) + ColA.rgb * pow(beat, 16.0) * glow * 0.5) * part;
			else c += (ColA.rgb * core * 5.0 + ColB.rgb * (glow * 0.85 + wire * 2.2 + pow(beat, 8.0) * glow)) * part;
			sum += (core * 0.7 + glow * 0.12) * part;
			continue;
		}
		float z = sx - Tm * speed;
		float n1 = Noise3.SampleLevel(Noise3Sampler, float3(p * 0.42, frac(z * 0.42 * slow)) + seed, 0).r, n2 = Noise3.SampleLevel(Noise3Sampler, float3(p * 1.15, frac(z * 1.15 * slow)) - seed, 0).r;
		if (kind == 8)
		{
			// steam under pressure: a white jet that swells into clouds and tears at the top. The side towards the sun is bright
			float wide = lerp(R0, R1, pow(u, 0.75)), b2 = saturate(1.0 - dot(p, p) / (wide * wide * 1.25));
			float puff = n1 * 0.80 + n2 * 0.38, f = pow(b2, 0.8) * lerp(1.75, 1.05, u) + puff - lerp(1.10, 1.72, smoothstep(0.20, 1.0, u));
			float den = saturate(f * 2.0) * smoothstep(0.0, 0.03, u) * smoothstep(0.35, 1.9, tt);
			float3 h = float3(p, z) + toSun * 0.55;
			float n3 = Noise3.SampleLevel(Noise3Sampler, float3(h.xy * 0.42, frac(h.z * 0.42 * slow)) + seed, 0).r, side = dot(p, toSun.xy) / wide;
			float lit = saturate(0.42 + (n1 - n3) * 2.2 + side * 0.55);
			float a = 1.0 - exp(-den * dd * (1.0 + g * g) * (Ab - Aa) / N * 2.6);
			c += trans * a * (SunCol.rgb * SunDir.w * (0.16 + 1.10 * lit) + AmbSky.rgb * (0.78 + 0.42 * lit));
			trans *= 1.0 - a;
			continue;
		}
		if (kind == 3)
		{
			float f = pow(body, 1.2) * 1.30 - u * 0.30 - (0.98 - n1 * 0.85 - n2 * 0.45), heat = saturate(f * 1.3) * lerp(1.0, smoothstep(1.0, 0.70, u), open), jet = pow(body, 3.0) * smoothstep(0.30, 0.0, u);
			float a = 1.0 - exp(-(heat * 1.5 + jet) * part);
			c += trans * a * (ColB.rgb * smoothstep(0.0, 0.45, heat) * 1.25 + ColA.rgb * smoothstep(0.40, 1.0, heat) * 2.4 + ColA.rgb * jet * 1.6);
			trans *= 1.0 - a * 0.8;
		}
		else if (kind == 2)
		{
			float inner = exp(-rho2 * 7.0) * smoothstep(0.42, 0.06, u + (n2 - 0.5) * 0.14), outer = body * smoothstep(1.0, 0.15, u) * smoothstep(0.34, 0.72, n1 * 0.7 + n2 * 0.35 - u * 0.10);
			float needle = exp(-rho2 * 15.0) * lerp(0.55 + 0.75 * n2, 0.35, smoothstep(0.2, 1.0, u)) * lerp(1.0, smoothstep(1.0, 0.45, u), open);
			c += (ColA.rgb * inner * 3.2 + ColB.rgb * (outer * 1.7 + body * body * smoothstep(0.6, 0.0, u) * 1.4) + lerp(ColB.rgb, ColA.rgb, 0.35) * needle * 1.9) * part;
			trans *= exp(-inner * part);
		}
		else
		{
			float m = body * smoothstep(0.0, 0.06, u) * smoothstep(1.0, 0.72, u), streak = smoothstep(0.50, 0.78, n1 * 0.55 + n2 * 0.5) * m;
			sum += m * part;
			c += lerp(ColB.rgb, ColA.rgb, 0.5) * (streak * 0.34 + smoothstep(0.40, 0.0, u) * body * body * body * 0.34 + m * 0.018) * part;
		}
	}
	float K = ColB.w;
	if (kind < 2 || kind == 9)
	{
		// hot air: you see what it does to the things behind it, and a warm breath in the light
		float haze = smoothstep(0.05, 0.85, sum) * K;
		float2 off = (float2(m1, m2) - 0.5) * 0.030 * saturate(sum) * saturate(2.5 / max(tc, 0.4));
		float3 behind = DecodeSceneColorAndAlpharForMaterialNode(ScreenAlignedPosition(GetScreenPosition(Parameters)) + off).rgb;
		Op = haze * 0.96;
		return behind * Op + c * K;
	}
	Op = (kind == 8 ? 1.0 - trans : kind < 4 ? (1.0 - trans) * 0.6 : saturate(sum)) * K;
	return c * K;
}
//! vertex
//! in WP WorldNoOffset
//! in U UV
//! in Tm Time
//! param Way vector 100,0,0,5 [prim 0]
//! param Bend vector 0,0,0,30 [prim 4]
//! param ColA vector 1,0.8,0.5,0 [prim 8]
//! param From vector 0,0,0,0 [prim 16]
float3 W = Way.xyz, d = normalize(W);
float3 s = normalize(cross(d, abs(d.z) > 0.95 ? float3(1, 0, 0) : float3(0, 0, 1))), t = cross(s, d);
float ang = U.x * 6.2831853, u = saturate(U.y), len = length(W) * 0.01;
int kind = (int)(ColA.w + 0.5);
float r = lerp(Way.w, Bend.w, u) * 1.30 + 2.0;                  // room for everything the pixels work out themselves
r *= U.y > 1.0 ? 2.0 - U.y : U.y < 0.0 ? 1.0 + U.y : 1.0;
return From.yzw + W * u + Bend.xyz * u * u + (s * cos(ang) + t * sin(ang)) * r - WSDemote(WP);
