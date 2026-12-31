// Northern lights: curtains that hang from east to west, a hundred kilometres up. One sees the sum of all that lies along the way.
// Used by the sky, and with fewer steps by the ice below it
struct FNorth
{
	Texture3D N; SamplerState S; float Time;
	float Tap(float3 p) { return N.SampleLevel(S, p, 0).b; }
	/** p: a place on the layer, x along the curtains. Gives how far away from each of four curtains it is, in widths of a curtain */
	float4 Far(float2 p, float2 warp)
	{
		float t = Time * 0.045;
		float4 off = float4(-2.9, -0.55, 1.35, 4.1), w1 = float4(0.62, 0.81, 0.55, 0.38), ph = float4(0.0, 2.1, 4.4, 1.2);
		float4 a1 = float4(0.62, 0.46, 0.70, 1.0), x = p.x + warp.x * 1.7;
		// large folds, small folds, and what the noise makes of them
		float4 f = off + a1 * sin(x * w1 + ph + t * float4(0.9, -1.2, 0.7, -0.6)) + 0.21 * sin(x * w1 * 2.9 + ph * 1.7 - t * float4(2.1, 1.6, -1.9, 1.1)) + 0.085 * sin(x * w1 * 7.7 + ph * 3.1 + t * 3.7) + warp.y * 1.5;
		return abs(p.y - f);
	}
	float3 Look(float3 d, float jitter, int Steps)
	{
		float3 sum = 0;
		float low = d.z + 0.085;
		float2 flat = d.xy / low;
		// what is far away is seen through more of it, and it is thinner there
		float dist = length(flat), t = Time;
		float4 thin = 0.085 * (1.0 + min(dist, 6.0) * 0.07) * float4(1.0, 0.8, 1.2, 1.7);
		for (int i = 0; i < Steps; ++i)
		{
			// more steps where it is bright: at the lower edge
			float k = (i + jitter) / Steps;
			k *= k * 0.55 + 0.45;
			float2 p = flat * (1.0 + k * 0.95);
			float2 warp = N.SampleLevel(S, float3(p * float2(0.021, 0.034) + float2(t * 0.0011, 0.0), 0.31 + t * 0.0009), 0).rb - 0.5;
			float4 far = Far(p, warp) / thin, body = exp(-far * far) + 0.16 * exp(-far * 0.33);
			// rays: thin bright strings in the curtain, and waves of light that run along it
			float along = p.x + warp.x * 2.4;
			float rays = Tap(float3(along * 0.33, 0.13 + t * 0.0042, 0.62)) * 0.55 + Tap(float3(along * 1.21 + 0.4, 0.71 - t * 0.0085, 0.18)) * 0.45;
			rays = smoothstep(0.33, 0.68, rays);
			float wave = 0.42 + 0.95 * smoothstep(0.38, 0.66, Tap(float3(along * 0.045 - t * 0.0061, 0.44, 0.05 + t * 0.0013)));
			float4 mine = body * float4(1.0, 0.92, 0.62, 0.45);
			float high = lerp(0.16, 0.62, rays);                              // rays reach higher than the rest
			float tall = exp(-k / high * 1.15) * smoothstep(0.0, 0.035, k);
			float3 green = float3(0.06, 1.00, 0.34), cyan = float3(0.05, 0.62, 0.72), violet = float3(0.56, 0.14, 0.98), pink = float3(1.00, 0.20, 0.50);
			float3 c = lerp(green, cyan, smoothstep(0.10, 0.34, k));
			c = lerp(c, violet, smoothstep(0.24, 0.62, k));
			c = lerp(c, pink, smoothstep(0.055, 0.0, k) * 0.75 * rays);
			// the curtains farther south are redder
			float3 all = c * (mine.x + mine.y + mine.z) + lerp(c, pink, 0.45) * mine.w;
			sum += all * tall * (0.30 + 1.15 * rays) * wave * (0.25 + 1.5 * k);      // k grows in larger and larger steps
		}
		sum *= 3.4 / Steps * smoothstep(0.0, 0.13, d.z) / (1.0 + dist * 0.09);
		return sum / (1.0 + 0.55 * max(sum.r, max(sum.g, sum.b)));
	}
};