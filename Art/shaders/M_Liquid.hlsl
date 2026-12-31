//! model DefaultLit
//! flags worldnormal
//! in WP World
//! in N VertexNormal
//! in V View
//! in L Local
//! param Liquid vector 0.35,0.75,1.0,0.6
//! param Slosh vector 0,0,0,0
//! param Can vector -9.6,0,0,8.3
//! param High vector -15.5,15.5,0,0
//! global SunDir SunCol AmbSky AmbGround Sea
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Spec float Specular
//! out Nrm float3 Normal
#include "common.hlsl"
// Looks into a glass tank: the ray is followed through the cylinder (Can: middle and radius, High: bottom and top, all in centimetres of the mesh)
float3 v = normalize(-float3(dot(V, normalize(TransformLocalVectorToWorld(Parameters, float3(1, 0, 0)))), dot(V, normalize(TransformLocalVectorToWorld(Parameters, float3(0, 1, 0)))), dot(V, normalize(TransformLocalVectorToWorld(Parameters, float3(0, 0, 1))))));
float3 p = L - Can.xyz;
float r = Can.w;
float level = lerp(High.x, High.y, saturate(Liquid.a));
float t = Sea.x;
float wave = 0.10 * sin(p.x * 0.9 + t * 3.1) + 0.08 * sin(p.y * 1.1 - t * 2.6);
float3 up = normalize(float3(-Slosh.x * 0.022, -Slosh.y * 0.022, 1.0));
// way through the glass to the far wall
float a = max(dot(v.xy, v.xy), 1e-5), b = dot(p.xy, v.xy), c = dot(p.xy, p.xy) - r * r;
float far = (-b + sqrt(max(b * b - a * c, 0.0))) / a;
float cap = abs(v.z) > 1e-4 ? ((v.z > 0.0 ? High.y : High.x) - p.z) / v.z : 1e5;
far = max(min(far, cap), 0.01);
float h0 = dot(p, up) - level * up.z - wave;                    // above (+) or below (-) the surface where we look in
float dn = dot(v, up);
float hit = abs(dn) > 1e-4 ? -h0 / dn : -1.0;
bool cross_ = hit > 0.0 && hit < far;
float inWater = h0 < 0.0 ? (cross_ ? hit : far) : (cross_ ? far - hit : 0.0);
float3 tint = T.Srgb(Liquid.rgb);
float3 absorb = (1.0 - saturate(tint)) * 0.16 + 0.012;
float3 light = AmbSky.rgb * 1.1 + SunCol.rgb * 0.55;
float3 back = float3(0.20, 0.23, 0.26) * (0.55 + 0.45 * saturate(1.0 - far / (r * 2.2)));
float3 col = back * light;
float3 body = tint * light * 0.95;
float thick = 1.0 - exp(-inWater * 0.13);
col = col * exp(-absorb * inWater * 1.3);
col = lerp(col, body, thick * 0.80);
// the surface itself, bright towards the rim
if (cross_)
{
	float3 q = p + v * hit;
	float rim = smoothstep(r * 0.80, r * 0.99, length(q.xy));
	float f = 0.06 + 0.94 * pow(1.0 - abs(dn), 4.0);
	col = lerp(col, lerp(body * 1.25, light, 0.35), f * 0.65);
	col += light * rim * 0.28;
}
// line where the water touches the glass, bubbles on their way up
col += light * 0.45 * smoothstep(0.35, 0.05, abs(h0)) ;
if (h0 < 0.0)
{
	float ang = atan2(p.y, p.x) * r;
	float2 g = float2(ang, p.z - t * 3.0) / 1.7;
	float2 id = floor(g), fr = frac(g) - 0.5;
	float2 rnd = T.Hash2(id);
	float dd = length(fr - (rnd - 0.5) * 0.6);
	col += light * step(0.80, rnd.x) * smoothstep(0.13, 0.05, dd) * 0.35;
}
Base = float3(0.012, 0.014, 0.016);
Rough = 0.05;
Spec = 0.6;
Nrm = normalize(N);
return col;
