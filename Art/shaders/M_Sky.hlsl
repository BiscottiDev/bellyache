//! model Unlit
//! flags sky twosided nofog
//! in Air SkyLuminance
//! in V View
//! param Moon vector 0,0,1,0
//! param Sun vector 0,0,1,1
//! param Show vector 0,0,0,0
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Steps scalar 32
//! global SunCol AmbSky Sea Weather
#include "common.hlsl"
// Show: aurora, overcast, falling stars, golden hour. Moon.a: how dark it is
struct FSky
{
	Texture3D N; SamplerState S; float Time;
	float4 Tap(float3 p) { return N.SampleLevel(S, p, 0); }
	float Cloud(float3 p, float h, float cover)
	{
		// p in kilometres, h 0 at the bottom of the layer and 1 at the top
		float3 q = p * 0.115 + float3(Time * 0.00035, Time * 0.00012, 0);
		float4 a = Tap(q * float3(1, 1, 1.35));
		float big = Tap(p * 0.023 + 0.37).b;
		float shape = saturate(h * 7.0) * saturate((1.0 - h) * (1.25 + big));
		float d = a.r * 0.78 + a.b * 0.22 - (1.0 - cover * (0.62 + 0.62 * big)) + (shape - 1.0) * 0.52;
		if (d <= 0.0) return 0.0;
		float fine = Tap(q * 5.3 + 0.21).g;
		return saturate(d * 5.2 - (1.0 - fine) * 0.85 * (1.0 - saturate(d * 2.4)));
	}
	float3 Stars(float3 d, FTip T)
	{
		float3 s = 0;
		for (int i = 0; i < 2; ++i)
		{
			float3 q = d * (i ? 230.0 : 115.0), id = floor(q);
			float h = T.Hash1(id * 0.731 + i * 9.1);
			float tw = 0.75 + 0.25 * sin(Time * (1.5 + h * 3.0) + h * 900.0);
			s += smoothstep(i ? 0.976 : 0.987, 1.0, h) * smoothstep(0.42, 0.05, length(frac(q) - 0.5)) * tw * lerp(float3(0.70, 0.82, 1.25), float3(1.25, 0.95, 0.72), frac(h * 517.0)) * (i ? 0.35 : 0.9);
		}
		float band = exp(-pow(dot(d, normalize(float3(0.55, -0.72, 0.42))) * 3.3, 2.0));
		float dust = Tap(d * 0.55).b * 0.6 + Tap(d * 1.6 + 0.3).b * 0.4;
		return s * (0.7 + band * 1.8) + float3(0.030, 0.036, 0.070) * band * smoothstep(0.35, 0.8, dust);
	}
	float3 Aurora(float3 d, float jitter)
	{
		float3 sum = 0;
		const int N1 = 26;
		for (int i = 0; i < N1; ++i)
		{
			float k = (i + jitter) / N1, h = 1.0 + k * 1.1, t = Time * 0.0045;
			float2 p = d.xy / (d.z + 0.10) * h;
			float2 q = p * 0.034 + float2(t, t * 0.4);
			q += (Tap(float3(q * 1.7, t * 0.6)).rb - 0.5) * 0.15;
			float far = 1.0 + dot(d.xy, d.xy) / ((d.z + 0.10) * (d.z + 0.10)) * 0.035;
			float w = abs(Tap(float3(q, 0.3 + t * 0.2)).b - 0.5);
			float sheet = exp(-w * w * 1500.0 / far) / sqrt(far) * 1.3 * smoothstep(0.38, 0.62, Tap(float3(p * 0.012 - t * 0.3, 0.77)).b);
			float rays = 0.30 + 0.70 * smoothstep(0.30, 0.75, Tap(float3(q * 9.0, t * 3.0)).b);
			float3 c = lerp(lerp(float3(0.05, 1.0, 0.42), float3(0.08, 0.72, 0.95), smoothstep(0.1, 0.5, k)), float3(0.66, 0.16, 1.0), smoothstep(0.35, 1.0, k));
			sum += c * sheet * rays * exp(-k * 2.5) * smoothstep(0.0, 0.06, k);
		}
		return sum / N1 * smoothstep(0.03, 0.22, d.z);
	}
	float3 Streak(float3 d, float T2, float every, float chance, FTip T)
	{
		float id = floor(T2), t = frac(T2) * every;
		float3 h = frac(sin(float3(id * 12.7, id * 31.1, id * 7.9)) * 4375.5);
		if (t > 1.0 || h.x > chance) return 0;
		h.x /= chance;
		float3 a = normalize(float3(h.y * 2.0 - 1.0, h.x * 2.8 - 1.0, 0.35 + h.z * 0.5)), v = normalize(cross(a, float3(h.z - 0.5, h.y - 0.5, 0.6)));
		v *= -sign(v.z);
		float3 p = normalize(a + v * t * 0.55), q = d - p;
		float along = dot(q, v), off = length(q - v * along);
		return float3(0.9, 0.95, 1.2) * smoothstep(0.0026, 0.0, off) * smoothstep(-0.17, 0.0, along) * step(along, 0.002) * (1.0 - t);
	}
};
FSky K;
K.N = Noise3; K.S = Noise3Sampler; K.Time = Sea.x;
float3 d = -normalize(V);
float dark = Moon.a, over = Show.y;
float up = max(d.z, 0.0);
float3 c = Air;
// four neighbours share a random number and start a quarter of a step apart; what they see is averaged below, as if each took four times the samples
uint2 cell = uint2(Parameters.SvPosition.xy) & 1u;
float jitter = frac(InterleavedGradientNoise(floor(Parameters.SvPosition.xy * 0.5), ResolvedView.StateFrameIndexMod8) + ((cell.x ^ cell.y) * 2u + cell.y) * 0.25);

if (dark > 0.01 && d.z > -0.02)
{
	float clear = dark * (1.0 - over);
	c += float3(0.0035, 0.0085, 0.024) * clear * (0.6 + 0.8 * exp(-up * 3.0));
	c += K.Stars(d, T) * clear * smoothstep(0.0, 0.18, d.z);
	c += K.Streak(d, K.Time / 5.5, 5.5, 0.6, T) * clear * 1.6;
	if (Show.z > 0.0) for (int i = 0; i < 5; ++i) c += K.Streak(d, K.Time / (1.1 + i * 0.17) + i * 37.3, 1.1 + i * 0.17, Show.z, T) * float3(1.35, 1.0, 0.72) * 2.4 * clear;
	float m = dot(d, Moon.xyz);
	if (m > 0.985)
	{
		float3 x = normalize(cross(Moon.xyz, float3(0, 0, 1))), y = cross(x, Moon.xyz);
		float2 q = float2(dot(d, x), dot(d, y)) / 0.022;
		float r = length(q);
		float3 n = float3(q, sqrt(max(0.0, 1.0 - r * r)));
		float lit = smoothstep(-0.10, 0.45, dot(n, normalize(float3(-0.75, 0.35, 0.55))));
		float seas = 0.62 + 0.38 * smoothstep(0.35, 0.62, K.Tap(n * 0.31 + 0.2).b) + 0.12 * K.Tap(n * 1.9).g;
		c += smoothstep(1.0, 0.965, r) * float3(0.85, 0.92, 1.0) * lit * seas * 1.1 * clear;
		c += float3(0.30, 0.42, 0.62) * pow(saturate((m - 0.985) / 0.015), 3.0) * 0.10 * clear;
	}
}
float2 side = 1.0 - 2.0 * float2(cell);
float3 north = 0;
if (Show.x > 0.01 && d.z > 0.03) north = K.Aurora(d, jitter) * Show.x * 1.9 * (1.0 - over * 0.8);
north += 0.5 * side.x * ddx_fine(north);
north += 0.5 * side.y * ddy_fine(north);
c += max(north, 0.0);

// haze over the sea: bright and pale by day, a glowing band in the evening
{
	float low = exp(-up * 9.0) * (1.0 - over), side = pow(saturate(dot(normalize(d.xy + 1e-4), normalize(Sun.xy + 1e-4)) * 0.5 + 0.5), 3.0);
	c += low * (AmbSky.rgb * 0.30 + SunCol.rgb * (0.05 + 0.20 * side * Show.w));
}
float s = dot(d, Sun.xyz);
if (Sun.a > 0.0) c += MaterialExpressionSkyAtmosphereLightDiskLuminance(Parameters, 0, cos(0.0125)) * 0.012 * (1.0 - over);

// clouds: a slab between 0.9 and 2.3 km, marched
float3 L = dark > 0.5 ? Moon.xyz : Sun.xyz;
L.z = max(L.z, 0.10);
float toLight = saturate(dot(d, L));
float4 cloud = float4(0, 0, 0, 1);
if (d.z > 0.004)
{
	const float Low = 0.95, High = 2.35;
	float bend = d.z + 0.030;                                       // the earth is round
	float t0 = Low / bend, t1 = High / bend;
	float cover = lerp(0.40, 0.98, over) + 0.05 * sin(K.Time * 0.004);
	int n = (int)Steps;
	float dt = (t1 - t0) / n, seen = 1.0;
	float3 sum = 0;
	float phase = 0.55 + 0.55 * pow(toLight, 6.0) + 1.6 * pow(toLight, 48.0);
	float3 light = SunCol.rgb * 2.1 * phase, sky = AmbSky.rgb * 1.55 + Air * 0.35;
	float before = 0.0;
	float3 col = 0.0;
	for (int i = 0; i < n; ++i)
	{
		float t = t0 + (i + jitter) * dt;
		float3 p = d * t;
		float h = (t * bend - Low) / (High - Low);
		float far = exp(-t * 0.055), thick = saturate(far * 1.5);
		float den = K.Cloud(p, h, cover) * thick, piece = dt;
		if (before <= 0.0 && den > 0.0)
		{
			// where exactly does it begin? That way the offset of the samples hardly shows
			float a0 = max(t - dt, t0), b0 = t;
			for (int k = 0; k < 2; ++k)
			{
				float m = (a0 + b0) * 0.5;
				if (K.Cloud(d * m, (m * bend - Low) / (High - Low), cover) > 0.0) b0 = m; else a0 = m;
			}
			piece = t - (a0 + b0) * 0.5;
		}
		float tau = (before + den) * 0.5 * min(piece, 1.3);
		before = den;
		if (tau > 0.0005)
		{
			if (den > 0.0)
			{
				float shade = K.Cloud(p + L * 0.16, h + L.z * 0.16 / (High - Low), cover) + K.Cloud(p + L * 0.45, h + L.z * 0.45 / (High - Low), cover) * 1.4;
				float lit = exp(-shade * 1.45) * (0.62 + 0.38 * (1.0 - exp(-den * 5.0))) + 0.10 * exp(-shade * 0.35);
				col = light * lit + sky * (0.42 + 0.58 * saturate(h * 1.2));
				col = lerp(Air * 1.02, col, saturate(far * 1.25));
			}
			float a = 1.0 - exp(-tau * 7.5);
			sum += seen * a * col;
			seen *= 1.0 - a;
			if (seen < 0.02) break;
		}
	}
	cloud = float4(sum, seen);
}
cloud += 0.5 * side.x * ddx_fine(cloud);
cloud += 0.5 * side.y * ddy_fine(cloud);
if (d.z > 0.004)
{
	float seen = saturate(cloud.a);
	c = lerp(c, c * seen + max(cloud.rgb, 0.0), smoothstep(0.004, 0.05, d.z));
	// thin feathers of ice crystals far above, combed by the wind
	float2 q = d.xy / (d.z + 0.22);
	float2 w = mul(float2x2(0.86, 0.5, -0.5, 0.86), q) * float2(1.0, 1.9) + K.Time * float2(0.004, 0.001);
	w += 0.42 * sin(w.yx * float2(1.3, 0.9) + float2(0.4, 2.1)) + 0.17 * sin(w.yx * float2(3.1, 2.7) + 1.3);      // from sines: a warp out of the 8-bit noise would draw contour lines
	float th = K.Tap(float3(w * 0.16, 0.4)).b * 0.46 + K.Tap(float3(w * float2(0.31, 0.62) + 0.3, 0.7)).b * 0.29 + K.Tap(float3(w * float2(0.46, 1.70), 0.1)).b * 0.16 + K.Tap(float3(w * float2(0.62, 3.60), 0.55)).b * 0.09;
	float veil = smoothstep(0.50, 0.74, th) * smoothstep(0.44, 0.70, K.Tap(float3(q * 0.075 + 0.2, 0.9)).b) * smoothstep(0.10, 0.38, d.z) * (1.0 - over);
	c += seen * veil * (SunCol.rgb * (0.55 + 0.8 * pow(toLight, 8.0)) + AmbSky.rgb * 0.5) * 0.30;
}
// a storm swallows everything
c = lerp(c, (AmbSky.rgb * 1.05 + SunCol.rgb * 0.10), over * over * 0.72);
return max(c, 0.0);
