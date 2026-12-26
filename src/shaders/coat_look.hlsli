// What the coats look like. The graphics card draws the bodies of the game and the sample in the menu with this text, and
// the tests run the very same text as C++ (shader_math.hh), so all of them agree. Only the common part of both languages
// is allowed here: no swizzles, every number with an f.

// A point of a body. Directions are those of a stage: right, up, towards the viewer. The stage turns with the camera but
// never tilts, so the lamps stand well from everywhere.
struct CoatPoint {
  float3 normal;
  float3 eye;    // the direction to the eye
  float3 place;  // on the body, about 1 from the middle to the end; y is up
  float pixel;   // how much of that one pixel covers
  float wire;    // 1 on the edges of the triangles
  float time;    // seconds
};

struct CoatLook {
  float3 color;  // linear, 1 is the brightest colour of the screen
  float opacity;
  float glow;  // light around the body
};

// The numbers of game::Material.
static const int kCoatSolid = 1;
static const int kCoatGlass = 2;
static const int kCoatMetal = 3;
static const int kCoatVelvet = 4;
static const int kCoatNeon = 5;
static const int kCoatHologram = 6;
static const int kCoatSmoke = 7;
static const int kCoatMesh = 8;

inline float coat_wave(float x) { return 0.5f + 0.5f * sin(6.2831853f * x); }

inline float coat_hash(float3 cell) {
  float3 p = float3(frac(cell.x * 0.1031f), frac(cell.y * 0.1031f), frac(cell.z * 0.1031f));
  float mixed = p.x * (p.z + 31.32f) + p.y * (p.y + 31.32f) + p.z * (p.x + 31.32f);
  p = p + float3(mixed, mixed, mixed);
  return frac((p.x + p.y) * p.z);
}

inline float coat_noise(float3 at) {
  float3 cell = float3(floor(at.x), floor(at.y), floor(at.z));
  float3 rest = at - cell;
  float x = rest.x * rest.x * (3.0f - 2.0f * rest.x);
  float y = rest.y * rest.y * (3.0f - 2.0f * rest.y);
  float z = rest.z * rest.z * (3.0f - 2.0f * rest.z);
  float low = lerp(lerp(coat_hash(cell), coat_hash(cell + float3(1.0f, 0.0f, 0.0f)), x),
                   lerp(coat_hash(cell + float3(0.0f, 1.0f, 0.0f)), coat_hash(cell + float3(1.0f, 1.0f, 0.0f)), x), y);
  float high = lerp(lerp(coat_hash(cell + float3(0.0f, 0.0f, 1.0f)), coat_hash(cell + float3(1.0f, 0.0f, 1.0f)), x),
                    lerp(coat_hash(cell + float3(0.0f, 1.0f, 1.0f)), coat_hash(cell + float3(1.0f, 1.0f, 1.0f)), x), y);
  return lerp(low, high, z);
}

inline float coat_clouds(float3 at) {
  return 0.52f * coat_noise(at) + 0.27f * coat_noise(at * 2.03f + float3(7.1f, 1.7f, 3.3f)) + 0.14f * coat_noise(at * 4.1f + float3(2.9f, 9.2f, 5.1f)) +
         0.07f * coat_noise(at * 8.3f + float3(4.4f, 6.6f, 0.8f));
}

// The room that shines in polished things: a dark floor, a sky, a window at the upper left and a strip lamp behind the
// right shoulder. The light of the level has no part in it: it is almost dark there.
inline float coat_room(float3 way, float rough) {
  float soft = 0.02f + 0.5f * rough;
  float ground = lerp(0.13f, 0.012f, saturate(way.y * -2.2f));
  float sky = lerp(0.62f, 0.10f, saturate(way.y * 1.25f));
  float light = lerp(ground, sky, smoothstep(-soft, soft, way.y));

  float3 window_side = normalize(float3(0.75f, 0.0f, 0.66f));
  float3 window_at = normalize(float3(-0.52f, 0.58f, 0.63f));
  float3 window_up = cross(window_at, window_side);
  float ahead = dot(way, window_at);
  float across = dot(way, window_side) / max(ahead, 0.05f);
  float along = dot(way, window_up) / max(ahead, 0.05f);
  float pane = (1.0f - smoothstep(0.34f, 0.36f + soft, abs(across))) * (1.0f - smoothstep(0.42f, 0.44f + soft, abs(along))) * smoothstep(0.0f, 0.3f, ahead);
  float bars = max(1.0f - smoothstep(0.018f, 0.034f + 0.4f * soft, abs(across)), 1.0f - smoothstep(0.018f, 0.034f + 0.4f * soft, abs(along + 0.06f)));
  light = light + pane * (1.35f + 1.5f * along) * (1.0f - bars * saturate(1.0f - 2.0f * rough));  // the upper end is the brighter one

  float strip = dot(way, normalize(float3(0.93f, 0.12f, -0.34f)));
  light = light + 1.5f * smoothstep(0.90f - 0.4f * soft, 0.955f + 0.2f * soft, strip) * (1.0f - smoothstep(0.55f, 0.9f, abs(way.y)));
  return light;
}

inline CoatLook coat_made(float3 color, float opacity, float glow) {
  CoatLook look;
  look.color = color;
  look.opacity = saturate(opacity);
  look.glow = saturate(glow);
  return look;
}

inline float3 coat_grey(float light) { return float3(light, light, light); }

// `color` is linear, `strength` is from 0 to 1.
inline CoatLook coat_look(int material, float3 color, float strength, CoatPoint p) {
  float facing = saturate(dot(p.normal, p.eye));
  float edge = 1.0f - facing;
  float3 away = p.normal * (2.0f * dot(p.normal, p.eye)) - p.eye;  // where the eye looks after the reflection
  float3 lamp = normalize(float3(-0.52f, 0.58f, 0.63f));

  if (material == kCoatSolid) {  // paint: matt, with soft shadows
    float key = saturate(0.62f * dot(p.normal, lamp) + 0.38f);
    float back = saturate(dot(p.normal, normalize(float3(0.8f, -0.1f, -0.5f))));
    float shine = pow(saturate(dot(away, lamp)), 18.0f);
    return coat_made(color * (0.13f + 1.0f * key * key + 0.32f * back) + coat_grey(0.10f * shine), 0.2f + 0.8f * strength, 0.0f);
  }
  if (material == kCoatGlass) {  // one looks through it; only the edges and the reflections are thick
    float mirror = 0.05f + 0.95f * pow(edge, 3.2f);
    float bend = 1.0f / 1.35f;
    float inside = sqrt(max(1.0f - bend * bend * (1.0f - facing * facing), 0.0f));
    float3 through = p.eye * -bend + p.normal * (bend * facing - inside);  // the window once more, upside down
    float reflected = coat_room(away, 0.02f);
    float refracted = coat_room(through, 0.10f);
    float rim = pow(edge, 2.0f);
    float3 light = coat_grey(reflected * mirror) + color * (0.30f * refracted + 1.15f * rim + 0.10f);
    float shine = 0.62f * saturate((reflected - 0.6f) * 0.8f);
    light = light + (color * 0.35f + coat_grey(0.65f)) * shine;
    return coat_made(light, 0.05f + 0.30f * strength + 0.70f * rim + shine, 0.0f);
  }
  if (material == kCoatMetal) {  // from brushed to a mirror: the room moves over it with every step
    float rough = 0.62f * (1.0f - strength) * (1.0f - strength);
    float grain = 1.0f + 0.9f * rough * (coat_noise(float3(p.place.x * 9.0f, p.place.y * 260.0f, p.place.z * 9.0f)) - 0.5f) * saturate(1.0f - p.pixel * 60.0f);
    float reflected = coat_room(away, rough) * grain;
    float bare = pow(edge, 5.0f);
    float3 tint = lerp(color * 1.12f + coat_grey(0.03f), coat_grey(1.0f), 0.55f * bare);
    float burnt = max(reflected - 1.0f, 0.0f);
    return coat_made(tint * (0.03f + 0.95f * reflected) + coat_grey(0.22f * burnt), 1.0f, 0.0f);
  }
  if (material == kCoatVelvet) {  // dark in the middle, fine hair catches the light at the edges
    float fade = saturate(1.0f - p.pixel * 60.0f);
    float hair = lerp(1.0f, 0.62f + 0.76f * coat_noise(float3(p.place.x * 170.0f, p.place.y * 95.0f, p.place.z * 170.0f)), fade);
    float brushed = 0.80f + 0.40f * coat_noise(p.place * 7.0f);
    float sheen = pow(edge, 2.3f) * (1.00f + 1.40f * strength) * brushed;
    float key = saturate(0.5f * dot(p.normal, lamp) + 0.5f);
    return coat_made((color * (0.030f + 0.12f * key * key) + lerp(color, coat_grey(1.0f), 0.10f) * sheen) * hair, 1.0f, 0.0f);
  }
  if (material == kCoatNeon) {  // a dark tube: the light sits in its outline and runs up in pulses
    float rim = pow(edge, 1.6f);
    float hot = pow(edge, 4.0f);
    float at = p.place.y * 0.9f - p.time * 0.35f + 0.18f * coat_noise(p.place * 5.0f);
    float pulse = pow(coat_wave(at), 10.0f);
    float inner = 0.10f + 0.16f * strength + 0.10f * saturate(dot(p.normal, lamp));
    float3 light = color * (inner + (1.10f + 0.70f * strength) * rim + 0.55f * pulse) + coat_grey((0.55f + 0.45f * strength) * hot + 0.16f * pulse * rim);
    return coat_made(light, 1.0f, (0.30f + 0.60f * strength) * (0.55f + 0.45f * rim));
  }
  if (material == kCoatHologram) {  // lines of light that climb, and a wave that runs through
    float step_of_lines = max(0.013f, 4.5f * p.pixel);
    float lines = smoothstep(0.25f, 0.75f, coat_wave(p.place.y / step_of_lines - p.time * 0.9f));
    float run = frac(p.place.y * 0.42f - p.time * 0.22f);
    float wave = smoothstep(0.86f, 0.985f, run) * (1.0f - smoothstep(0.985f, 1.0f, run));
    float rim = pow(edge, 1.7f);
    float flicker = 0.93f + 0.07f * coat_wave(p.time * 5.3f) * coat_wave(p.time * 1.9f);
    float3 light = color * ((0.45f + 0.85f * rim + 1.1f * wave) * (0.55f + 0.60f * lines)) + coat_grey(0.22f * wave + 0.12f * rim * lines);
    return coat_made(light * flicker, ((0.08f + 0.42f * strength) * (0.25f + 0.75f * lines) + 0.65f * rim + 0.45f * wave) * flicker, 0.0f);
  }
  if (material == kCoatSmoke) {  // no surface at all: clouds that rise and melt at the edge
    float3 at = float3(p.place.x * 7.0f, p.place.y * 5.0f - p.time * 0.45f, p.place.z * 7.0f);
    float bent = coat_noise(at * 0.8f + float3(0.0f, p.time * -0.11f, 3.7f));
    float cloud = coat_clouds(at + float3(1.5f * bent, 0.7f * bent, -1.2f * bent));
    float thick = smoothstep(0.34f, 0.64f, cloud);
    float melt = smoothstep(0.05f, 0.75f, facing);
    return coat_made(color * (0.16f + 0.95f * thick * thick) + coat_grey(0.16f * thick * thick * thick), (0.10f + 0.90f * thick) * melt * (0.40f + 0.60f * strength), 0.0f);
  }
  if (material == kCoatMesh) {  // the net the body is made of
    float rim = pow(edge, 2.5f);
    float beam = 0.75f + 0.45f * smoothstep(0.55f, 1.0f, coat_wave(p.place.y * 0.6f - p.time * 0.25f));
    return coat_made(color * (1.05f * beam) + coat_grey(0.18f * p.wire * beam), p.wire * (0.45f + 0.55f * strength) + 0.05f + 0.16f * rim, 0.0f);
  }
  return coat_made(coat_grey(0.0f), 0.0f, 0.0f);
}

// Linear light as the numbers of the screen. What is brighter than the screen can be goes over to white.
inline float3 coat_screen(float3 color) {
  float over = max(color.x - 1.0f, 0.0f) + max(color.y - 1.0f, 0.0f) + max(color.z - 1.0f, 0.0f);
  float3 full = color + coat_grey(0.35f * over);
  return float3(pow(saturate(full.x), 0.4545f), pow(saturate(full.y), 0.4545f), pow(saturate(full.z), 0.4545f));
}

// A point of the relief that stands for a body in the menu.
struct CoatForm {
  float3 normal;  // right, up, towards the viewer
  float wire;
  float cover;
};

inline CoatForm coat_form_of(float red, float green, float blue, float alpha) {
  CoatForm form;
  float x = 2.0f * red - 1.0f;
  float y = 2.0f * green - 1.0f;
  form.normal = normalize(float3(x, y, sqrt(max(1.0f - x * x - y * y, 0.001f))));
  form.wire = blue;
  form.cover = alpha;
  return form;
}
