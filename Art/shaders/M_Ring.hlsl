//! model Unlit
//! blend Premultiplied
//! flags twosided worldnormal
//! in Q UV 0
//! in Tm Time
//! param Rings vector 1,0.66,0,1
//! param Tint vector 1,1,1,1
//! out Op float Opacity
// On the ice below somebody who flies. Q: metres from where the belly will land. Rings: radius of the ring that shrinks, of the one
// that waits for it, how close they are (0..1), how much there is to see of all this
struct FRing { float Line(float d, float w, float f) { return smoothstep(w + f, max(w - f, 0.0), abs(d)); } };
FRing G;
float r = length(Q), f = max(fwidth(r), 0.003), turn = atan2(Q.y, Q.x) * 0.159155, near = Rings.z;
// three arcs that go round and close when it is time
float seg = abs(frac(turn * 3.0 + Tm * 0.25) - 0.5) * 2.0, open = 1.0 - smoothstep(0.80, 0.86, seg) * (1.0 - smoothstep(0.55, 0.95, near));
float d1 = r - Rings.x, d0 = r - Rings.y;
float a1 = G.Line(d1, lerp(0.026, 0.050, near), f) * open, g1 = exp(-abs(d1) * lerp(10.0, 6.0, near)) * open;
float a0 = G.Line(d0, 0.020, f), g0 = exp(-abs(d0) * 13.0);
// four marks around the one that waits, and a breath of light in between
float cross4 = min(abs(Q.x), abs(Q.y)), marks = smoothstep(0.018 + f, 0.018, cross4) * smoothstep(0.02, 0.05, d0) * smoothstep(0.24, 0.20, d0) * (1.0 - near);
float fill = smoothstep(Rings.x, Rings.y, r) * step(Rings.y, r) * 0.05 + smoothstep(Rings.y, 0.0, r) * 0.05 * near;
float3 hot = lerp(Tint.rgb, 1.0, 0.45);
float edge = smoothstep(4.15, 3.6, r) * Rings.w * Tint.a;
// a dark hem, or one would not find it on snow
float hem = saturate(G.Line(d1, lerp(0.075, 0.11, near), f * 2.0) * open + G.Line(d0, 0.058, f * 2.0) * 0.7 - a1 - a0);
Op = saturate(a1 * 0.9 + a0 * 0.75 + marks * 0.5 + hem * 0.42) * edge;
return (hot * (a1 * 1.25 + a0 * 0.62 + marks * 0.5) + Tint.rgb * (g1 * lerp(0.30, 0.75, near) + g0 * 0.24 + fill)) * edge;
//! vertex
// closer to the eye, but at the same place in the picture: ice that is not flat would cover it
float3 to = ResolvedView.TranslatedWorldCameraOrigin - Parameters.WorldPosition;
return to * 0.045;
