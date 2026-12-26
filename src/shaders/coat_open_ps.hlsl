// Marks where a body is in the open: the depth of the scene lets only these pixels through.
struct Input {
  float4 along : TEXCOORD10_centroid;
  float4 normal : TEXCOORD11_centroid;
  float4 color : COLOR0;
  float4 picture[2] : TEXCOORD0;
  nointerpolation uint body : PRIMITIVE_ID;
  float4 fog : TEXCOORD7;
  float3 position : TEXCOORD9;
  float4 pixel : SV_Position;
};

struct Output {
  float4 mark : SV_Target0;
  float depth : SV_Depth;
};

Output main(Input input) {
  // The game may move hair and clothes a little further than they are here, so the body counts as nearer than it is.
  // The depth of this engine is a constant divided by the distance, and the distance is in w.
  const float distance = input.pixel.w;
  const float nearer = max(distance - 5, distance * 0.9f);
  Output output;
  output.mark = 1;
  output.depth = input.pixel.z * distance / nearer;
  return output;
}
