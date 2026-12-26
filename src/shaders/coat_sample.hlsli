// The sample of the coats in the menu: a flat picture with a relief. Like coat_look.hlsli this text is read by both languages;
// who includes it has a function `CoatForm coat_form(float x, float y)` with a point of the relief, x and y from 0 to 1.

// What to lay over the picture: numbers of the screen, already multiplied by the cover.
struct CoatLight {
  float3 light;
  float cover;
};

struct CoatSample {
  int material;
  float3 color;  // linear
  float strength;
  float high;   // of the picture, in its widths
  float span;   // how much of a whole body is on the picture
  float pixel;  // of the screen, in widths of the picture
  float time;
};

inline CoatLook coat_sample_look(CoatSample s, float x, float y, CoatForm form) {
  // The stage turns a little to and fro, so that the reflections move as they do in the game.
  float turn = 0.42f * sin(s.time * 0.7f);
  float aside = sin(turn);
  float ahead = cos(turn);
  float3 n = form.normal;
  float3 eye = normalize(float3((0.5f - x) * 0.5f, (y - 0.5f) * 0.5f * s.high, 1.0f));
  CoatPoint p;
  p.normal = float3(n.x * ahead + n.z * aside, n.y, n.z * ahead - n.x * aside);
  p.eye = float3(eye.x * ahead + eye.z * aside, eye.y, eye.z * ahead - eye.x * aside);
  p.place = float3((x - 0.5f) * 2.0f, (0.5f - y) * 2.0f * s.high, 0.5f * n.z) * s.span;
  p.pixel = 2.0f * s.span * s.pixel;
  p.wire = form.wire;
  p.time = s.time;
  return coat_look(s.material, s.color, s.strength, p);
}

inline CoatLight coat_sample(CoatSample s, float x, float y, float noise) {
  CoatLight made;
  made.light = float3(0.0f, 0.0f, 0.0f);
  made.cover = 0.0f;
  CoatForm form = coat_form(x, y);
  if (form.cover > 0.0f) {
    CoatLook look = coat_sample_look(s, x, y, form);
    made.cover = look.opacity * form.cover;
    made.light = coat_screen(look.color) * made.cover;
  }
  if (s.material == kCoatNeon && made.cover < 0.99f) {  // the light in the air, as in coat_show_ps.hlsl
    float reach = 30.0f * s.pixel;
    float3 air = float3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 24; ++i) {  // bound: 24 looks around
      float share = (float(i) + 0.5f) / 24.0f;
      float angle = noise * 6.2831853f + float(i) * 2.3999632f;
      float u = x + cos(angle) * reach * share;
      float v = y + sin(angle) * reach * share / s.high;
      CoatForm other = coat_form(u, v);
      if (other.cover > 0.0f) {
        CoatLook look = coat_sample_look(s, u, v, other);
        air = air + coat_screen(look.color) * (look.glow * other.cover * (1.0f - share) * (1.0f - share));
      }
    }
    made.light = made.light + air * (2.6f / 24.0f * (1.0f - made.cover));
  }
  return made;
}
