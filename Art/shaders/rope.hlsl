// A tube that follows a curve of four points (the first is the component itself). uv0: turns around 0..1, way along 0..1
struct FRope
{
	float3 At(float t, float3 b, float3 c, float3 d) { float u = 1.0 - t; return 3.0 * u * u * t * b + 3.0 * u * t * t * c + t * t * t * d; }
	float3 Way(float t, float3 b, float3 c, float3 d) { float u = 1.0 - t; float3 v = 3.0 * u * u * b + 6.0 * u * t * (c - b) + 3.0 * t * t * (d - c); return dot(v, v) < 1e-4 ? normalize(d + float3(0, 0, 1e-3)) : normalize(v); }
	float3 Out(float3 way, float a)
	{
		float3 x = normalize(cross(way, abs(way.z) > 0.95 ? float3(1, 0, 0) : float3(0, 0, 1))), y = cross(way, x);
		return x * cos(a * 6.2831853) + y * sin(a * 6.2831853);
	}
};
FRope Ro;
