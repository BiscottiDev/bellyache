// uv0: metres along the spine (+ front), metres out along a wing or fin (+ right, - left)
struct FAnimal
{
	/** Rolls the wing up like a real one: it bends more and more towards the tip, which follows later. span: metres from the joint to the tip */
	float3 Flap(float out_, float angle, float late, float span, float3 up, float3 right)
	{
		float s = sign(out_), left = abs(out_) * 100.0, piece = span * 100.0 / 5.0;
		float2 o = 0.0;
		for (int i = 0; i < 5; ++i)
		{
			float part = i < 4 ? min(left, piece) : left, a = angle + late * i / 4.0;
			o += part * float2(cos(a) - 1.0, sin(a));
			left -= part;
		}
		return right * s * o.x + up * o.y;
	}
};
FAnimal An;
