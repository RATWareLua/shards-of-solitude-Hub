// Puts the layer with the bodies onto the finished picture of the game, behind a vertex shader of its canvas.
Texture2DArray<float4> g_layer : register(t0);  // in the open, behind walls, notes, marks of what is in the open

struct Input {
  float2 at : TEXCOORD0;
  float4 color : TEXCOORD1;  // x: 1 if any coat glows
  float4 hit : TEXCOORD2;
  float4 pixel : SV_Position;
};

float4 body_at(int2 at) { return g_layer.Load(int4(at, g_layer.Load(int4(at, 3, 0)).x > 0.5f ? 0 : 1, 0)); }

float4 main(Input input) : SV_Target0 {
  uint width, height, slices;
  g_layer.GetDimensions(width, height, slices);
  const float2 size = float2(width, height);
  const float2 here = input.at * size;
  const int2 nearest = int2(here);

  float2 shift = 0;
  bool covered = false;
  [unroll] for (int i = 0; i < 9; ++i) {
    const float2 note = g_layer.Load(int4(nearest + int2(i % 3 - 1, i / 3 - 1), 2, 0)).zw;
    if (any(note != 0)) {
      covered = true;
      shift = (note - 0.5f) / 250;
    }
  }

  float4 body = 0;
  if (covered) {
    // The engine shifts every frame by a part of a pixel. Taken back, this smooths the edges without a trail.
    const float2 from = here + float2(0.5f, -0.5f) * shift * size;
    const int2 middle = int2(from);
    float whole = 0;
    [unroll] for (int k = 0; k < 9; ++k) {
      const int2 at = middle + int2(k % 3 - 1, k / 3 - 1);
      const float2 far = float2(at) + 0.5f - from;
      const float weight = exp(-2.6f * dot(far, far));
      body += body_at(at) * weight;
      whole += weight;
    }
    body /= whole;
  }

  float3 air = 0;
  [branch] if (input.color.x > 0.5f && body.a < 0.99f) {
    const float reach = size.y * 0.030f;
    const float turn = frac(52.9829189f * frac(dot(input.pixel.xy, float2(0.06711056f, 0.00583715f)))) * 6.2831853f;
    [loop] for (int look = 0; look < 24; ++look) {  // bound: 24 looks around
      if (look == 8 && all(air <= 0)) break;  // most of the screen is far from any body
      const int n = look * 3 % 24 + look / 8;
      const float share = (n + 0.5f) / 24;
      float2 way;
      sincos(turn + n * 2.3999632f, way.y, way.x);
      const int2 at = int2(here + way * reach * share);
      const float2 glow = g_layer.Load(int4(at, 2, 0)).xy;
      if (glow.x + glow.y > 0) {
        const bool open = g_layer.Load(int4(at, 3, 0)).x > 0.5f;
        const float power = open ? glow.x : glow.y;
        air += g_layer.Load(int4(at, open ? 0 : 1, 0)).rgb * power * (1 - share) * (1 - share);
      }
    }
    air = air / 24 * 2.6f * (1 - body.a);
  }
  if (body.a <= 0 && all(air <= 0)) discard;
  return float4(body.rgb + air, body.a);
}
