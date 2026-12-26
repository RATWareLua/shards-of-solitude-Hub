// Stand-ins for the shaders of the game: the same inputs and outputs, very simple insides.
cbuffer Box : register(b1) { float4 g_box; float4 g_color; };  // left, right, depth, how far it is turned to the side

#if defined(CANVAS)
struct Between {
  float2 at : TEXCOORD0;
  float4 color : TEXCOORD1;
  float4 hit : TEXCOORD2;
  float4 pixel : SV_Position;
};
#else
struct Between {
  float4 along : TEXCOORD10_centroid;
  float4 normal : TEXCOORD11_centroid;
  float4 color : COLOR0;
  float4 picture[2] : TEXCOORD0;
  nointerpolation uint body : PRIMITIVE_ID;
  float4 fog : TEXCOORD7;
  float3 position : TEXCOORD9;
  float4 pixel : SV_Position;
};
#endif

#if defined(VERTEX)
Between main(float3 corner : ATTRIBUTE0) {
  Between output = (Between)0;
  output.pixel = float4(lerp(g_box.x, g_box.y, corner.x), corner.y * 2 - 1, g_box.z, 1);
#if defined(CANVAS)
  output.at = float2(corner.x, 1 - corner.y);
  output.color = g_color;
#else
  output.normal = float4(normalize(float3(g_box.w, -1, 0)), 1);  // the camera looks along y, z is up
  output.position = float3(output.pixel.x * 40, 100, output.pixel.y * 40);
#endif
  return output;
}
#elif defined(CANVAS)
Texture2D<float4> g_picture : register(t0);
SamplerState g_sampler : register(s0);
float4 main(Between input) : SV_Target0 { return g_picture.Sample(g_sampler, input.at) * input.color; }
#elif defined(SOLID)
float4 main(Between input) : SV_Target0 { return g_color; }
#elif defined(OPEN)
float4 main(Between input) : SV_Target0 { return float4(1, 1, 0, 1); }  // never to be seen
#else
float4 main(Between input) : SV_Target0 { return float4(0, 1, 1, 1); }  // never to be seen
#endif
