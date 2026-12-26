// Draws the sample of a coat in the menu. VERTEX: the corners of the place, a little wider for the light in the air.
#include "coat_look.hlsli"

cbuffer Quad : register(b0) {  // CoatQuad in coat_quad.hh
  float4 g_place;              // from, to
  float4 g_part;               // of the texture: from, to
  float4 g_color;              // linear, strength
  float4 g_more;               // size of the screen, span, time
  int g_material;
};

#ifdef VERTEX
float4 main(uint corner : SV_VertexID) : SV_Position {
  const float2 share = float2(corner & 1, corner >> 1);
  const float2 at = lerp(g_place.xy - 32, g_place.zw + 32, share);
  return float4(at.x / g_more.x * 2 - 1, 1 - at.y / g_more.y * 2, 0, 1);
}
#else
Texture2D g_sheet : register(t0);
SamplerState g_smooth : register(s0);

CoatForm coat_form(float x, float y) {
  CoatForm form;
  form.normal = float3(0, 0, 1);
  form.wire = 0;
  form.cover = 0;
  if (x > 0 && y > 0 && x < 1 && y < 1) {
    const float4 texel = g_sheet.SampleLevel(g_smooth, lerp(g_part.xy, g_part.zw, float2(x, y)), 0);
    form = coat_form_of(texel.x, texel.y, texel.z, texel.w);
  }
  return form;
}

#include "coat_sample.hlsli"

float4 main(float4 pixel : SV_Position) : SV_Target0 {
  const float2 size = g_place.zw - g_place.xy;
  const float2 at = (pixel.xy - g_place.xy) / size;
  CoatSample s;
  s.material = g_material;
  s.color = g_color.xyz;
  s.strength = g_color.w;
  s.high = size.y / size.x;
  s.span = g_more.z;
  s.pixel = 1 / size.x;
  s.time = g_more.w;
  const float noise = frac(52.9829189f * frac(dot(pixel.xy, float2(0.06711056f, 0.00583715f))));
  const CoatLight made = coat_sample(s, at.x, at.y, noise);
  return float4(made.light, made.cover);
}
#endif
