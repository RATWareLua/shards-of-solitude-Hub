// The body of Miyuki or of an item in both of its coats at once, behind a vertex shader of the engine. Which of the two is
// shown is decided in coat_show_ps.hlsl. The inputs and the places of the buffers are those of the shader of
// MI_Unlit_Blend_DS that stands here in the game.
#include "coat_look.hlsli"

cbuffer View : register(b0) { float4 g_view[170]; };
cbuffer Material : register(b2) { float4 g_material[8]; };
StructuredBuffer<float4> g_bodies : register(t0);  // the scene of the engine: 44 of them for every mesh

struct Input {
  float4 along : TEXCOORD10_centroid;
  float4 normal : TEXCOORD11_centroid;
  float4 color : COLOR0;
  float4 picture[2] : TEXCOORD0;
  nointerpolation uint body : PRIMITIVE_ID;
  float4 fog : TEXCOORD7;
  float3 position : TEXCOORD9;  // the camera is at zero
  float4 pixel : SV_Position;
#ifdef WIRE
  float3 corners : SV_Barycentrics;
#endif
};

struct Output {
  float4 open : SV_Target0;
  float4 hidden : SV_Target1;
  float4 notes : SV_Target2;  // glow of both, and how far the engine has shifted this frame
};

float3 linear_color(float packed) {
  uint bits = (uint)(packed + 0.5f);
  float3 screen = float3((bits >> 16) & 255, (bits >> 8) & 255, bits & 255) / 255.0f;
  return pow(screen, 2.2f);
}

float4 painted(CoatLook look) { return float4(coat_screen(look.color) * look.opacity, look.opacity); }

Output main(Input input) {
  const float3 right = g_view[16].xyz;  // of the camera; always level
  const float3 towards = float3(-right.y, right.x, 0);
  const float3x3 stage = float3x3(right, float3(0, 0, 1), towards);

  const uint first = input.body * 44;
  const float3 middle_far = g_bodies[first + 18].xyz;
  const float3 middle = g_bodies[first + 19].xyz;
  const float3 half_size = float3(g_bodies[first + 17].w, g_bodies[first + 26].w, g_bodies[first + 27].w);
  const float size = max(max(half_size.x, half_size.y), max(half_size.z, 1));
  const float3 place = (input.position - g_view[124].xyz) - middle + (g_view[121].xyz - middle_far) * 2097152.0f;

  CoatPoint p;
  p.eye = normalize(mul(stage, -input.position));
  p.normal = normalize(mul(stage, input.normal.xyz));
  if (dot(p.normal, p.eye) < 0) p.normal = -p.normal;
  p.place = place.xzy / size;
  p.pixel = length(fwidth(input.position)) / size;
  p.time = g_view[163].z;
#ifdef WIRE
  const float3 step_of_corner = max(fwidth(input.corners), 1e-6f);
  const float3 pixels = input.corners / step_of_corner;
  const float line_at = 1 - smoothstep(0.55f, 1.55f, min(pixels.x, min(pixels.y, pixels.z)));
  // Where the lines of tiny triangles run into each other they get paler, so that the body does not become a solid spot.
  const float crowded = saturate((max(step_of_corner.x, max(step_of_corner.y, step_of_corner.z)) - 0.16f) * 4);
  p.wire = line_at * lerp(1, 0.5f, crowded);
#else
  // A graphics card that does not tell where in its triangle a pixel is: even squares over the body.
  const float3 cell = abs(frac(p.place * 16) - 0.5f) * 2;
  const float thick = saturate(0.10f + 32 * p.pixel);
  p.wire = 0.9f * smoothstep(1 - thick, 1 - 0.4f * thick, max(cell.x, max(cell.y, cell.z)));
#endif

  // Both coats as four numbers: colour, then material and half the strength.
  const float4 coats = float4(g_material[3].xyz, g_material[4].w);
  const CoatLook open = coat_look((int)coats.y, linear_color(coats.x), saturate(frac(coats.y) * 2), p);
  const CoatLook hidden = coat_look((int)coats.w, linear_color(coats.z), saturate(frac(coats.w) * 2), p);

  Output output;
  output.open = painted(open);
  output.hidden = painted(hidden);
  output.notes = float4(open.glow, hidden.glow, 0.5f + 250 * (g_view[30].xy - g_view[34].xy));
  return output;
}
