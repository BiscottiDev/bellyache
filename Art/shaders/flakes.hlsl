// Little cards that stay where they are in the air while the box around the camera moves. Shared by both halves of M_Flakes.
struct FFlakes
{
	/** Tangent of half a pixel */
	float Pixel(float Lens, float High) { return 1.0 / max(Lens * High, 1.0); }
	/** Metres from the camera. R: four random numbers of the card */
	float3 Place(float4 R, float3 Drift, float4 Box, float3 Cam, float Tm, float Sway)
	{
		float f = 0.8 + floor(R.w * 8.0) * 0.05;          // everybody at their own pace, in steps of 1/20 so that the wrap never jumps
		float3 p = R.xyz * Box.xyz + Drift * f + float3(sin(Tm * 1.1 + R.x * 80.0), cos(Tm * 0.9 + R.z * 80.0), sin(Tm * 0.8 + R.y * 60.0) * 0.5) * 0.32 * Sway;
		return (frac((p - Cam) / Box.xyz + 0.5) - 0.5) * Box.xyz;
	}
	float Fade(float3 rel, float3 Box, float Near)
	{
		float l = length(rel);
		return smoothstep(0.5, 0.34, max(abs(rel.x) / Box.x, abs(rel.y) / Box.y)) * smoothstep(0.5, 0.38, abs(rel.z) / Box.z) * smoothstep(Near * 0.25, Near, l);
	}
};
FFlakes Fl;
