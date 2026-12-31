//! domain UI
//! model Unlit
//! blend Translucent
//! in U UV 0
//! in ColA ColourAlpha
//! param Face texture /Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture colour
//! out Op float Opacity
// A friend's picture in a round window
float2 p = U * 2.0 - 1.0;
float d = length(p) - 1.0, w = max(fwidth(d), 1e-4);
Op = saturate(0.5 - d / w) * ColA;
return Face.SampleLevel(FaceSampler, U, 0).rgb * (0.92 + 0.10 * (1.0 - U.y));
