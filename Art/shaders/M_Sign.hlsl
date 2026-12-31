//! model DefaultLit
//! flags instanced worldnormal
//! in WP World
//! in N VertexNormal
//! in U UV 0
//! param Cell vector 0,0,1,1 [prim 8]
//! param State vector 0,1,0,0 [prim 0]
//! param Sheet texture /Game/Tip/Tex/T_signs_s
//! out Base float3 BaseColor
//! out Rough float Roughness
//! out Occ float Occlusion
//! out Nrm float3 Normal
#include "common.hlsl"
// painted boards. Cell: corner and size of the picture on the sheet
float4 c = Sheet.Sample(SheetSampler, Cell.xy + saturate(U) * Cell.zw);
Base = c.rgb * (0.94 + 0.10 * T.Noise(float3(U * float2(60, 14), 1)));
Rough = 0.5;
Occ = State.y;
Nrm = normalize(N);
return c.rgb * State.w * 0.55;
