//! model Unlit
//! blend Premultiplied
//! flags twosided worldnormal
//! in Q UV 0
//! in K UV 1
//! in E UV 2
//! in C Colour
//! in PD PixelDepth
//! in Tm Time
//! global SunDir SunCol AmbSky
//! out Op float Opacity
#include "common.hlsl"
// What a belly leaves behind. Q: across -1..1, metres along. K: 0 a cut in the ice, 1 light; age 0..1. E: how much, and on which side it pressed
float x = Q.x, age = K.y, much = E.x;
Op = 0.0;
if (much < 0.004 || age > 0.995) return 0.0;
if (K.x > 0.5)
{
	// light: a hot core and a coloured hem, thinner towards its end
	float g = saturate(1.0 - abs(x)), young = pow(1.0 - age, 2.2);
	float beat = 0.82 + 0.18 * sin(Q.y * 2.2 - Tm * 26.0);
	return (C * (g * g * 0.65 + pow(g, 5.0) * 1.7) + pow(g, 9.0) * 1.1) * much * young * beat * smoothstep(18.0, 160.0, PD);
}
// ---- cut ice: two edges, and what was scratched out between them
float far = fwidth(x), side = E.y;
float press = lerp(1.0, saturate(0.5 + 0.9 * side * sign(x)), saturate(abs(side)));                 // the edge it lay on cuts deeper
float d = abs(abs(x) - 0.62), w = lerp(0.045, 0.10, much);
float cut = smoothstep(w + far, max(w - far, 0.0), d) * press;
float lane = floor((x + 1.0) * 13.0), h = T.Hash2(float2(lane, 3.7)).x, dash = T.Noise(float3(Q.y * (0.35 + 0.5 * h), lane * 7.3, 1.3));
float scratch = smoothstep(0.30, 0.95, h * 0.55 + dash * 0.62) * smoothstep(1.0, 0.55, abs(x)) * smoothstep(0.35, 0.08, far) * saturate(0.45 + 0.75 * side * x);
float powder = smoothstep(0.42, 0.70, T.Noise(float3(Q.y * 1.7, x * 3.0, 5.1)) * 0.6 + T.Noise(float3(Q.y * 5.0, x * 8.0, 9.1)) * 0.4) * smoothstep(1.0, 0.3, abs(x)) * much;
float a = saturate(cut * (0.35 + 0.65 * much) + scratch * 0.55 * much + powder * 0.35) * pow(1.0 - age, 1.4) * smoothstep(9000.0, 4000.0, PD);
float3 snow = AmbSky.rgb * 1.15 + SunCol.rgb * (0.35 + 0.65 * saturate(SunDir.z)) * 1.1;
Op = a * 0.85;
return snow * a * 0.95;
//! vertex
//! in K UV 1
float3 to = ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition;
return K.x > 0.5 ? float3(0, 0, 0) : to * 0.012;
