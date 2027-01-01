//! model Unlit
//! flags sky twosided nofog
//! in Air SkyLuminance
//! in V View
//! param Moon vector 0,0,1,0
//! param Sun vector 0,0,1,1
//! param Show vector 0,0,0,0
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! param Steps scalar 32
//! param Turn scalar 0
//! param Cover scalar 0.4
//! in Cam Camera
//! param World scalar 0
//! param Home vector 0,0,1,0.2
//! param Earth texture /Game/Tip/Tex/T_earth colour
//! param Lights texture /Game/Tip/Tex/T_earth_m mask
//! global SunCol AmbSky Sea Weather
#include "common.hlsl"
#include "aurora.hlsl"
// Show: aurora, overcast, falling stars, golden hour. Moon.a: how dark it is
// World, as in EBellyWorld: 1 inside of an iceberg, 2 above a volcano, 3 below the sea, 4 on the moon, 5 above the clouds. Home: where one sees the Earth from the moon, a: how large
struct FSky
{
	Texture3D N; SamplerState S; float Time;
	Texture2D Map, Town; SamplerState MapS, TownS;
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
	/** Our own galaxy, from a place without any air: a bright band with dark lanes in it */
	float3 Way(float3 d)
	{
		float3 axis = normalize(float3(0.62, -0.58, 0.53)), core = normalize(cross(axis, float3(0.3, 0.2, 1.0)));
		float b = dot(d, axis), near = saturate(dot(d, core) * 0.5 + 0.5);
		float a = Tap(d * 0.42 + 0.13).b * 0.55 + Tap(d * 1.15 + 0.4).r * 0.30 + Tap(d * 3.1).g * 0.15, lane = Tap(d * float3(0.85, 0.85, 1.6) + 0.71).r * 0.6 + Tap(d * 2.6 + 0.2).r * 0.4;
		float wide = exp(-pow(b * lerp(5.5, 2.9, near), 2.0)), thin = exp(-pow((b + (a - 0.5) * 0.10) * 9.0, 2.0));
		float g = wide * (0.25 + 1.15 * smoothstep(0.30, 0.72, a)) * (0.35 + 1.1 * near) * (1.0 - 0.88 * thin * smoothstep(0.42, 0.60, lane));
		return g * lerp(float3(0.10, 0.14, 0.30), float3(0.34, 0.24, 0.17), near * near * wide) + float3(0.10, 0.015, 0.055) * smoothstep(0.60, 0.78, a) * wide * near;
	}
	/** The Earth, seen from the moon. Hide: what is behind it */
	float3 Planet(float3 d, float4 H, float3 Sn, float pixel, float dark, out float hide)
	{
		hide = 0.0;
		if (dot(d, H.xyz) < 0.5) return 0.0;
		float3 x = normalize(cross(float3(0, 0, 1), H.xyz)), y = cross(H.xyz, x);
		float2 q = float2(dot(d, x), dot(d, y)) / H.w;
		float r = length(q);
		if (r > 1.9) return 0.0;
		float e = pixel / H.w, z = sqrt(saturate(1.0 - r * r));
		hide = smoothstep(1.0 + e, 1.0 - e, r);
		float3 n = x * q.x + y * q.y - H.xyz * z, axis = normalize(y * 0.92 + x * 0.39), east = normalize(cross(axis, H.xyz)), front = cross(east, axis);
		if (dot(east, x) < 0.0) east = -east;
		if (dot(front, H.xyz) > 0.0) front = -front;
		float lon = atan2(dot(n, east), dot(n, front)), lat = asin(clamp(dot(n, axis), -1.0, 1.0));
		float2 uv = float2(lon / 6.2831853 + 0.53 - Time * 0.00022, 0.5 - lat / 3.1415927);
		float lod = max(0.0, log2(326.0 * e) + log2(1.0 / max(z, 0.25)));
		float4 land = Map.SampleLevel(MapS, uv, lod);
		float cloud = smoothstep(0.10, 0.80, Map.SampleLevel(MapS, uv + float2(Time * 0.00005, 0.0), lod).a), under = smoothstep(0.10, 0.80, Map.SampleLevel(MapS, uv + float2(0.0022, -0.0016), lod).a);
		float toSun = dot(n, Sn), day = smoothstep(-0.09, 0.24, toSun), ocean = saturate((land.b - max(land.r, land.g)) * 14.0);
		float3 c = land.rgb * 1.5 + ocean * float3(0.004, 0.030, 0.085);
		c *= 1.0 - 0.55 * under * (1.0 - cloud);
		c = lerp(c, float3(0.93, 0.96, 1.0), cloud * 0.94);
		c *= day * (0.30 + 0.85 * saturate(toSun)) * lerp(float3(1.5, 0.62, 0.30), float3(1.0, 1.0, 1.0), smoothstep(-0.02, 0.30, toSun));
		c += pow(saturate(dot(n, normalize(Sn - d))), 70.0) * ocean * (1.0 - cloud) * day * float3(1.3, 1.15, 0.9);
		c += Town.SampleLevel(TownS, uv, max(0.0, lod - 1.0)).r * float3(1.0, 0.60, 0.24) * smoothstep(0.04, -0.14, toSun) * (1.0 - 0.8 * cloud) * 0.55;
		// the thin blue line that is all we have
		c = lerp(c, float3(0.24, 0.53, 1.05) * day * 1.15, pow(1.0 - z, 2.4) * 0.80);
		float3 out1 = normalize(x * q.x + y * q.y + 1e-5);
		float halo = (r > 1.0 ? exp(-(r - 1.0) * 17.0) + 0.16 * exp(-(r - 1.0) * 4.5) : 0.0) * smoothstep(-0.35, 0.45, dot(out1, Sn));
		return (c * hide + float3(0.16, 0.42, 1.0) * halo * 0.70) * lerp(1.45, 0.62, dark);
	}
	/** How high the sea of clouds stands here. Metres */
	float Crest(float2 p)
	{
		float a = N.SampleLevel(S, float3(p * 0.00021 + 0.13, 0.35), 0).b, b = N.SampleLevel(S, float3(p * 0.00083 + float2(Time * 0.0011, Time * 0.0005), 0.62 + Time * 0.0004), 0).r;
		return -128.0 + 86.0 * smoothstep(0.28, 0.68, a) + 92.0 * (b - 0.40);
	}
	float Foam(float3 p, float crest)
	{
		float d = (crest - p.z) * 0.034;
		if (d <= -0.05) return 0.0;
		float3 q = p * 0.0037 + float3(Time * 0.0030, 0.0, Time * 0.0014);
		return saturate(d * 1.9 - (Tap(q).g * 0.62 + Tap(q * 2.7 + 0.3).g * 0.38) * 0.95 * (1.0 - saturate(d * 0.42)) + 0.12);
	}
	/** The sea of clouds, from above. o: the eye, metres. Gives light, and what goes through */
	float4 Deck(float3 o, float3 d, float jitter, int n, float3 L, float3 light, float3 sky, float3 far, float north)
	{
		const float Hi = 6.0, Lo = -190.0;
		if (d.z > -0.0016) return float4(0, 0, 0, 1);
		o.z = max(o.z, Hi + 1.0);
		float t0 = (Hi - o.z) / d.z, t1 = min((Lo - o.z) / d.z, t0 + 2600.0), was = t0, seen = 1.0, dt = (t1 - t0) / n;
		float3 sum = 0;
		for (int i = 0; i < n; ++i)
		{
			float t = t0 + (i + jitter) * dt;
			float3 p = o + d * t;
			float top = Crest(p.xy), den = Foam(p, top);
			if (den > 0.0)
			{
				// where exactly does it begin?
				float a0 = was, b0 = t;
				if (seen > 0.99) for (int k = 0; k < 4; ++k) { float m = (a0 + b0) * 0.5; float3 x = o + d * m; if (Foam(x, Crest(x.xy)) > 0.0) b0 = m; else a0 = m; }
				float3 x = o + d * min(b0 + 7.0, t);
				float piece = max(t - b0, 4.0), high = Crest(x.xy), a = 1.0 - exp(-den * piece * 0.085);
				float3 u = x + L * 15.0, w = x + L * 46.0;
				float shade = Foam(u, Crest(u.xy)) * 0.75 + Foam(w, Crest(w.xy)) * 1.15, lift = saturate((x.z + 128.0) / 118.0), in1 = saturate((high - x.z) * 0.03);
				float3 col = light * (exp(-shade * 1.35) * (0.72 + 0.28 * in1) + 0.10 * exp(-shade * 0.30)) + sky * (0.30 + 0.75 * lift) * (1.0 - 0.30 * in1);
				// the lights of the north lie on them, in large patches
				float hue = Tap(float3(x.xy * 0.00013 + Time * 0.0009, 0.8)).b;
				col += lerp(float3(0.05, 1.0, 0.38), float3(0.45, 0.20, 1.0), smoothstep(0.42, 0.62, hue)) * north * (0.10 + 0.55 * smoothstep(0.35, 0.65, Tap(float3(x.xy * 0.00035 - Time * 0.0016, 0.22)).b)) * lift;
				float mist = 1.0 - exp(-t * 0.00020);
				sum += seen * a * lerp(col, far, mist);
				seen *= 1.0 - a;
				if (seen < 0.02) break;
			}
			was = t;
		}
		// nothing goes on forever, not even a hole
		sum += seen * lerp(sky * 0.32 + light * 0.05, far, 1.0 - exp(-t1 * 0.00020));
		return float4(sum, 0.0);
	}
};
FSky K;
K.N = Noise3; K.S = Noise3Sampler; K.Time = Sea.x;
K.Map = Earth; K.MapS = EarthSampler; K.Town = Lights; K.TownS = LightsSampler;
int world = (int)(World + 0.5);
bool feel = ResolvedView.RealTimeReflectionCapture > 0.0;          // this is not for the eye: what is seen here lights the world, and lies on the ice as a reflection
float3 d = -normalize(V);
float dark = Moon.a, over = Show.y;
float up = max(d.z, 0.0);
float3 c = Air;
// four neighbours share a random number and start a quarter of a step apart; what they see is averaged below, as if each took four times the samples
uint2 cell = uint2(Parameters.SvPosition.xy) & 1u;
float jitter = frac(InterleavedGradientNoise(floor(Parameters.SvPosition.xy * 0.5), ResolvedView.StateFrameIndexMod8) + ((cell.x ^ cell.y) * 2u + cell.y) * 0.25);

if (world == 3) return feel ? lerp(float3(0.10, 0.42, 0.52), AmbSky.rgb * float3(1.2, 1.6, 1.7) + SunCol.rgb * float3(0.05, 0.13, 0.13), saturate(d.z * 0.55 + 0.45)) * (0.14 + 0.86 * AmbSky.a) : 0.0;
if (world == 4)
{
	// no air: the stars are out at noon as well, and the sun is only a very bright one of them
	float3 pole = normalize(float3(-0.35, 0.55, 0.76)), ds = d * cos(Turn * 0.35) + cross(pole, d) * sin(Turn * 0.35) + pole * dot(pole, d) * (1.0 - cos(Turn * 0.35));
	float s = dot(d, Sun.xyz), hide = 0.0, pixel = 2.0 / max(ResolvedView.ViewToClip[1][1] * ResolvedView.ViewSizeAndInvSize.y, 1.0);
	float3 home = K.Planet(d, Home, Sun.xyz, pixel, dark, hide);
	c = (K.Stars(ds, T) * 1.25 + K.Way(ds) * 0.34) * lerp(0.62, 0.52, dark) * (1.0 - 0.6 * smoothstep(0.90, 1.0, s) * (1.0 - dark)) * (1.0 - hide) + home;
	c += K.Streak(d, K.Time / 7.5, 7.5, 0.5, T) * (1.0 - hide) * 1.3;
	float up1 = smoothstep(-0.03, 0.0, Sun.z), round1 = atan2(dot(d, cross(Sun.xyz, normalize(cross(Sun.xyz, float3(0.1, 0.2, 1.0))))), dot(d, normalize(cross(Sun.xyz, float3(0.1, 0.2, 1.0)))));
	float rays = pow(abs(cos(round1 * 3.0)), 60.0) + 0.5 * pow(abs(cos(round1 * 3.0 + 0.52)), 40.0);
	c += float3(1.0, 0.965, 0.90) * up1 * (smoothstep(cos(0.0145), cos(0.0115), s) * 55.0 + pow(saturate(s), 2600.0) * 5.0 + pow(saturate(s), 220.0) * 0.42 * (1.0 + 1.6 * rays) + pow(saturate(s), 18.0) * 0.035);
	// dust hangs over the edge of the world, and light in it
	if (d.z < 0.10) c += float3(0.30, 0.29, 0.30) * exp(-max(d.z, 0.0) * 46.0) * (0.10 * Sun.a + 0.012);
	if (feel) c = min(c, 3.0) + (d.z > 0.0 ? lerp(float3(0.012, 0.021, 0.048), float3(0.155, 0.160, 0.185), Sun.a) : lerp(float3(0.010, 0.016, 0.032), float3(0.42, 0.41, 0.40), Sun.a));
	return max(c, 0.0);
}
if (dark > 0.01 && d.z > -0.02)
{
	float clear = dark * (1.0 - over);
	c += float3(0.0035, 0.0085, 0.024) * clear * (0.6 + 0.8 * exp(-up * 3.0));
	// the stars turn about a point in the north, one round a day
	float3 pole = normalize(float3(-0.35, 0.55, 0.76));
	float3 ds = d * cos(Turn) + cross(pole, d) * sin(Turn) + pole * dot(pole, d) * (1.0 - cos(Turn));
	c += K.Stars(ds, T) * clear * smoothstep(0.0, 0.18, d.z);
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
FNorth North;
North.N = Noise3; North.S = Noise3Sampler; North.Time = K.Time;
if (Show.x > 0.01 && d.z > 0.0) north = North.Look(d, jitter, (int)(Steps * 0.75) + 6) * Show.x * (1.0 - over * 0.8);
north += 0.5 * side.x * ddx_fine(north);
north += 0.5 * side.y * ddy_fine(north);
c += max(north, 0.0);

// haze over the sea: bright and pale by day, a glowing band in the evening
{
	float low = exp(-up * 9.0) * (1.0 - over), side = pow(saturate(dot(normalize(d.xy + 1e-4), normalize(Sun.xy + 1e-4)) * 0.5 + 0.5), 3.0);
	c += low * (AmbSky.rgb * 0.30 + SunCol.rgb * (0.05 + 0.34 * side * Show.w));
	// opposite the sun the shadow of the earth comes up, and above it a pink belt
	float belt = exp(-pow((up - 0.13) / 0.085, 2.0)) * (1.0 - side), shadow = exp(-up * 14.0) * (1.0 - side);
	c += Show.w * (1.0 - over) * (belt * float3(0.115, 0.040, 0.075) + shadow * float3(0.010, 0.022, 0.060)) * (0.35 + Sun.a);
	c += Show.w * (1.0 - over) * exp(-up * 3.2) * side * float3(0.16, 0.045, 0.012) * (0.35 + Sun.a);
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
	float cover = lerp(Cover, 0.98, over) + 0.05 * sin(K.Time * 0.004);
	int n = (int)Steps;
	float dt = (t1 - t0) / n, seen = 1.0;
	float3 sum = 0;
	float phase = 0.55 + 0.55 * pow(toLight, 6.0) + 1.6 * pow(toLight, 48.0);
	float3 light = SunCol.rgb * 2.1 * phase, sky = AmbSky.rgb * 1.55 + Air * 0.35, fire = world == 2 ? float3(1.0, 0.17, 0.018) * (0.10 + 0.34 * dark) : 0.0;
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
				col = lerp(Air * 1.02, col, saturate(far * 1.25)) + fire * saturate(1.15 - h * 1.5) * exp(-t * 0.16);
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
	float2 q = d.xy / (d.z + 0.34);
	float2 w = mul(float2x2(0.86, 0.5, -0.5, 0.86), q) * 1.25 + K.Time * float2(0.004, 0.001);
	w += 0.55 * sin(w.yx * float2(1.1, 0.8) + float2(0.4, 2.1)) + 0.21 * sin(w.yx * float2(2.9, 2.3) + 1.3) + 0.08 * sin(w.yx * float2(7.1, 6.3) + float2(3.3, 0.2));      // from sines: a warp out of the 8-bit noise would draw contour lines
	float th = K.Tap(float3(w * 0.17, 0.4)).b * 0.40 + K.Tap(float3(w * float2(0.36, 0.50) + 0.3, 0.7)).b * 0.29 + K.Tap(float3(w * float2(0.80, 1.25), 0.1)).b * 0.19 + K.Tap(float3(w * float2(1.9, 3.1), 0.55)).b * 0.12;
	float veil = smoothstep(0.50, 0.76, th) * smoothstep(0.46, 0.72, K.Tap(float3(q * 0.075 + 0.2, 0.9)).b) * smoothstep(0.06, 0.34, d.z) * (1.0 - over) * lerp(1.0, 0.18, dark);
	c += seen * veil * (SunCol.rgb * (0.55 + 0.8 * pow(toLight, 8.0)) + AmbSky.rgb * 0.5) * 0.22;}
// a storm swallows everything
c = lerp(c, (AmbSky.rgb * 1.05 + SunCol.rgb * 0.10), over * over * 0.72);
if (world == 5)
{
	// ---- and below there is no sea, there are only more clouds
	float3 flat1 = normalize(float3(d.xy, 0.012)), edge = MaterialExpressionSkyAtmosphereViewLuminance(Parameters, flat1);
	float side5 = pow(saturate(dot(flat1.xy, normalize(Sun.xy + 1e-4)) * 0.5 + 0.5), 3.0);
	edge += AmbSky.rgb * 0.30 + SunCol.rgb * (0.05 + 0.34 * side5 * Show.w) + Show.w * side5 * float3(0.16, 0.045, 0.012) * (0.35 + Sun.a) + float3(0.0035, 0.0085, 0.024) * dark;
	float4 deck = K.Deck(WSDemote(Cam) * 0.01, d, feel ? 0.5 : jitter, feel ? 8 : (int)(Steps * 0.62) + 4, L, SunCol.rgb * (1.35 + 0.9 * pow(toLight, 6.0)), AmbSky.rgb * 1.25, edge, Show.x * (0.25 + 0.75 * dark));
	deck.rgb += 0.5 * side.x * ddx_fine(deck.rgb);
	deck.rgb += 0.5 * side.y * ddy_fine(deck.rgb);
	c = lerp(c, max(deck.rgb, 0.0), 1.0 - deck.a);
}
if (world == 2)
{
	// ash, lit from below by what burns there
	float low = exp(-abs(d.z) * 5.5);
	c = lerp(c, c * float3(0.92, 0.70, 0.58), 0.55) + float3(0.62, 0.105, 0.012) * low * (0.05 + 0.20 * dark);
	if (feel && d.z < 0.05) c = float3(1.9, 0.42, 0.06) * (0.30 + 0.30 * dark) * smoothstep(0.05, -0.35, d.z) + c * 0.5;
}
// the sun of a cave is dimmed (ATipSky::Step), but outside of it the day is as bright as ever. Blinding, for whoever looks up
if (world == 1 && !feel) c *= lerp(1.0, float3(8.0, 4.9, 3.7), Sun.a);
if (world == 1 && feel)
{
	// light that came through a hundred metres of ice: more of it from above, some of it from everywhere
	float open = smoothstep(0.55, 0.95, d.z);
	float3 ice = (AmbSky.rgb * 0.64 + SunCol.rgb * 0.12) * float3(0.42, 0.95, 1.30) * (0.30 + 0.70 * saturate(d.z * 0.6 + 0.4)) * (0.75 + 0.5 * K.Tap(d * 0.7).b);
	c = lerp(ice, min(c, 1.0) * 0.6 + ice, open * 0.25);
}
return max(c, 0.0);
