//! model Unlit
//! flags instanced
//! in L Local
//! in N VertexNormal
//! in V View
//! param State vector 0,1,0,0 [prim 0]
//! param Noise3 texture /Game/Tip/Tex/T_noise3 volume
//! global Sea
#include "common.hlsl"
// a real little sun: boiling cells, darker towards its rim, flares
float3 p = normalize(L);
float t = Sea.x * 0.035;
float a = Noise3.SampleLevel(Noise3Sampler, p * 0.55 + float3(t, t * 0.7, 0), 0).r;
float b = Noise3.SampleLevel(Noise3Sampler, p * 1.7 - float3(0, t * 1.6, t) + a * 0.10, 0).g;
float c = Noise3.SampleLevel(Noise3Sampler, p * 0.32 + 0.4 + float3(t * 0.4, 0, t * 0.3), 0).b;
float cell = saturate(a * 0.55 + b * 0.60);
float rim = 1.0 - saturate(dot(normalize(N), normalize(V)));
float3 deep = float3(1.0, 0.16, 0.012), mid = float3(1.0, 0.47, 0.07), hot = float3(1.0, 0.86, 0.48);
float3 col = lerp(deep, mid, smoothstep(0.25, 0.60, cell));
col = lerp(col, hot, smoothstep(0.55, 0.85, cell + (1.0 - rim) * 0.12));
col *= lerp(1.0, 0.16, smoothstep(0.72, 0.80, c) * smoothstep(0.5, 0.2, rim));       // spots
col += float3(1.0, 0.35, 0.05) * pow(rim, 3.0) * 0.8;
return col * (2.6 + State.w * 6.0);
