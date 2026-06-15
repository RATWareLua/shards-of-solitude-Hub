#include "game/esp.h"
#include "game/cfg.h"
#include "game/ue5.hpp"

#include "imgui.h"
#include <Windows.h>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstring>

using namespace game::ue5;

namespace game::esp
{
    char g_ritual_name[32] = "?";
    char g_ritual_date[32] = "?";
    int  g_padlock_code  = 0;
    bool g_padlock_found = false;

    template <typename T>
    static bool rd(const void* base, std::uint32_t off, T& out)
    {
        auto a = reinterpret_cast<std::uintptr_t>(base) + off;
        if (a < 0x10000) return false;
        out = *reinterpret_cast<const T*>(a);
        return true;
    }

    static bool ok_ptr(const void* p) { return reinterpret_cast<std::uintptr_t>(p) >= 0x10000; }

    static bool class_name_is(const UClass* cls, const char* str)
    {
        if (!ok_ptr(cls)) return false;
        auto* fname = reinterpret_cast<const FName*>(
            reinterpret_cast<std::uintptr_t>(cls) + ::base::UObject_Name);
        wchar_t buf[256]{};
        using fn_t = void(*)(const FName*, FString*);
        auto fn = reinterpret_cast<fn_t>(get_image_base() + ::engine::AppendString);
        FString fs(buf, 0, 256);
        fn(fname, &fs);
        for (int i = 0; ; ++i)
        {
            if (str[i] == '\0' && (fs.Count == 0 || buf[i] == L'\0')) return true;
            if (str[i] == '\0' || buf[i] == L'\0') return false;
            if ((wchar_t)(unsigned char)str[i] != buf[i]) return false;
        }
    }

    // кеш class -> item id, ring buffer щоб не переповнювався
    static constexpr int CACHE_N = 256;
    struct ClassCache
    {
        const UClass* keys[CACHE_N]{};
        int vals[CACHE_N]{};
        int count = 0, next = 0;
        bool ok = false;

        void reset() { count = 0; next = 0; ok = true; }

        int find(const UClass* k) const
        {
            for (int i = 0; i < count; ++i) if (keys[i] == k) return vals[i];
            return -2;
        }
        void put(const UClass* k, int v)
        {
            if (count < CACHE_N) { keys[count] = k; vals[count] = v; ++count; }
            else { keys[next] = k; vals[next] = v; next = (next + 1) % CACHE_N; }
        }
    };
    static ClassCache s_items;
    static ClassCache s_ritual;

    static int resolve_item(const UClass* cls)
    {
        if (!ok_ptr(cls)) return -1;
        if (!s_items.ok) s_items.reset();

        int c = s_items.find(cls);
        if (c != -2) return c;

        int r = -1;
        for (auto* p = cls; p && r < 0; p = get_super_class(p))
            for (int i = 0; i < cfg::g_item_count; ++i)
                if (cfg::g_items[i].cls && class_name_is(p, cfg::g_items[i].cls))
                    { r = i; break; }

        s_items.put(cls, r);
        return r;
    }

    static bool item_relevant(int id, const AActor* a)
    {
        if (cfg::g_items[id].vcheck == cfg::vchk_picture_correct)
        {
            bool ok = false;
            rd(reinterpret_cast<const std::uint8_t*>(a), sdk::picture::ThisPictureIsCorrect_, ok);
            return ok;
        }
        return true;
    }

    // камера + world-to-screen
    struct Cam { double x, y, z; float pitch, yaw, roll, fov; };

    static bool get_cam(UWorld* w, Cam& out)
    {
        auto gi = w->OwningGameInstance; if (!ok_ptr(gi)) return false;
        auto& lps = gi->LocalPlayers;   if (!lps.IsValidIndex(0) || !ok_ptr(lps[0])) return false;
        auto pc = lps[0]->PlayerController; if (!ok_ptr(pc)) return false;
        auto cm = pc->PlayerCameraManager;  if (!ok_ptr(cm)) return false;

        auto* pov = reinterpret_cast<const std::uint8_t*>(cm)
            + base::APlayerCameraManager_CameraCachePrivate + base::FCameraCacheEntry_POV;
        auto* loc = reinterpret_cast<const FVector*>(pov + base::FMinimalViewInfo_Location);
        auto* rot = reinterpret_cast<const FRotator*>(pov + base::FMinimalViewInfo_Rotation);
        auto* fov = reinterpret_cast<const float*>(pov + base::FMinimalViewInfo_FOV);
        out = { loc->X, loc->Y, loc->Z, (float)rot->Pitch, (float)rot->Yaw, (float)rot->Roll, *fov };
        if (out.fov <= 1.f || out.fov >= 180.f) out.fov = 90.f;
        return true;
    }

    struct W2S { double cx, cy, cz; float ax[3], ay[3], az[3]; float scx, scy, focal; };

    static W2S make_w2s(const Cam& c, float w, float h)
    {
        constexpr float deg = 3.14159265f / 180.f;
        float p = c.pitch * deg, y = c.yaw * deg, r = c.roll * deg;
        float SP = sinf(p), CP = cosf(p), SY = sinf(y), CY = cosf(y), SR = sinf(r), CR = cosf(r);
        W2S o;
        o.cx = c.x; o.cy = c.y; o.cz = c.z;
        o.ax[0] = CP*CY;                   o.ax[1] = CP*SY;                   o.ax[2] = SP;
        o.ay[0] = SR*SP*CY - CR*SY;        o.ay[1] = SR*SP*SY + CR*CY;        o.ay[2] = -SR*CP;
        o.az[0] = -(CR*SP*CY + SR*SY);     o.az[1] = CY*SR - CR*SP*SY;        o.az[2] = CR*CP;
        o.scx = w * .5f; o.scy = h * .5f;
        o.focal = o.scx / tanf(c.fov * .5f * deg);
        return o;
    }

    static bool project(const W2S& m, double wx, double wy, double wz, ImVec2& out)
    {
        float dx = (float)(wx - m.cx), dy = (float)(wy - m.cy), dz = (float)(wz - m.cz);
        float tx = dx*m.ay[0] + dy*m.ay[1] + dz*m.ay[2];
        float ty = dx*m.az[0] + dy*m.az[1] + dz*m.az[2];
        float tz = dx*m.ax[0] + dy*m.ax[1] + dz*m.ax[2];
        if (tz < 1.f) return false;
        out.x = m.scx + tx * m.focal / tz;
        out.y = m.scy - ty * m.focal / tz;
        return true;
    }

    // --- ритуал ---

    static std::uint8_t classify_ritual(const UClass* cls)
    {
        if (!ok_ptr(cls)) return 0;
        if (!s_ritual.ok) s_ritual.reset();

        int c = s_ritual.find(cls);
        if (c != -2) return (std::uint8_t)c;

        std::uint8_t r = 0;
        for (auto* p = cls; p; p = get_super_class(p))
        {
            if      (class_name_is(p, "BP_Pentagram_C"))       { r = 1; break; }
            else if (class_name_is(p, "BP_PadlockWithDoor_C")) { r = 2; break; }
        }
        s_ritual.put(cls, (int)r);
        return r;
    }

    static void read_pentagram(const AActor* a)
    {
        auto* b = reinterpret_cast<const std::uint8_t*>(a);
        bool iz = false, re = false;
        rd(b, sdk::pentagram::Izanami, iz); rd(b, sdk::pentagram::Remi, re);
        if      (iz) strncpy(g_ritual_name, "Izanami", sizeof(g_ritual_name) - 1);
        else if (re) strncpy(g_ritual_name, "Remi",    sizeof(g_ritual_name) - 1);

        bool ap = false, ju = false, de = false;
        rd(b, sdk::pentagram::April_8, ap); rd(b, sdk::pentagram::June_23, ju); rd(b, sdk::pentagram::December_13, de);
        if      (ap) strncpy(g_ritual_date, "8 April",     sizeof(g_ritual_date) - 1);
        else if (ju) strncpy(g_ritual_date, "23 June",     sizeof(g_ritual_date) - 1);
        else if (de) strncpy(g_ritual_date, "13 December", sizeof(g_ritual_date) - 1);
    }

    static void draw_ritual_hud()
    {
        char lines[3][96]; int n = 0;
        if (cfg::g.ritual_show_name) snprintf(lines[n++], 96, "Name: %s", g_ritual_name);
        if (cfg::g.ritual_show_date) snprintf(lines[n++], 96, "Date: %s", g_ritual_date);
        if (cfg::g.ritual_show_code)
        {
            if (g_padlock_found) snprintf(lines[n++], 96, "Code: %04d", g_padlock_code);
            else                 snprintf(lines[n++], 96, "Code: ?");
        }
        if (!n) return;

        auto dl = ImGui::GetBackgroundDrawList();
        const float pad = 6, lh = 18, th = 20, w = 180, x = 12, y = 12;
        float h = th + pad + n * lh + pad;
        dl->AddRectFilled({x, y}, {x+w, y+h}, IM_COL32(15,15,18,220), 4.f);
        dl->AddRectFilled({x, y}, {x+w, y+th}, IM_COL32(40,40,48,235), 4.f);
        dl->AddRect({x, y}, {x+w, y+h}, IM_COL32(0,0,0,255), 4.f);
        ImU32 tc = ImGui::GetColorU32(cfg::g.ritual_color);
        dl->AddText({x+pad, y+3}, tc, "RITUAL");
        for (int i = 0; i < n; ++i)
            dl->AddText({x+pad, y+th+pad+i*lh}, tc, lines[i]);
    }

    // сканимо акторів на пентаграму / замок, раз в 500ms
    static void scan_ritual(UWorld* world)
    {
        static unsigned long long last_tick = 0;
        auto now = GetTickCount64();
        if (now - last_tick < 500) return;
        last_tick = now;

        auto visit = [&](const AActor* a)
        {
            if (!ok_ptr(a) || !ok_ptr(a->ClassPrivate)) return;
            auto k = classify_ritual(a->ClassPrivate);
            if (k == 1) read_pentagram(a);
            else if (k == 2)
            {
                int code = 0;
                if (rd(reinterpret_cast<const std::uint8_t*>(a), sdk::padlock::PadlockCode, code))
                { g_padlock_code = code; g_padlock_found = true; }
            }
        };

        if (ok_ptr(world->PersistentLevel))
        {
            auto& as = world->PersistentLevel->Actors;
            for (int i = 0; i < as.Num(); ++i) if (as.IsValidIndex(i)) visit(as[i]);
        }
        auto& lv = world->Levels;
        for (int i = 0; i < lv.Num(); ++i)
        {
            if (!lv.IsValidIndex(i) || !ok_ptr(lv[i]) || lv[i] == world->PersistentLevel) continue;
            auto& as = lv[i]->Actors;
            for (int j = 0; j < as.Num(); ++j) if (as.IsValidIndex(j)) visit(as[j]);
        }
    }

    // --- esp кадр ---

    void run()
    {
        auto& io = ImGui::GetIO();
        auto world = get_world();
        if (!ok_ptr(world)) return;

        // скидаємо кеш при зміні рівня
        static UWorld* prev_world = nullptr;
        if (world != prev_world)
        {
            s_items.reset();
            s_ritual.reset();
            prev_world = world;
        }

        if (cfg::g.ritual_enabled)
        {
            scan_ritual(world);
            draw_ritual_hud();
        }

        if (!cfg::g.esp_enabled) return;

        Cam cam; if (!get_cam(world, cam)) return;
        W2S m = make_w2s(cam, io.DisplaySize.x, io.DisplaySize.y);
        auto dl = ImGui::GetBackgroundDrawList();
        ImU32 txt_col = ImGui::GetColorU32(cfg::g.text_color);
        float scr_bot = io.DisplaySize.y;
        float scr_mid = io.DisplaySize.x * .5f;
        double maxd = (double)cfg::g.max_distance * 100.0;

        auto draw_actor = [&](const AActor* a)
        {
            if (!ok_ptr(a) || !ok_ptr(a->RootComponent) || !ok_ptr(a->ClassPrivate)) return;
            int id = resolve_item(a->ClassPrivate);
            if (id < 0) return;
            auto t = cfg::g_items[id].group;
            if (!cfg::g.filter[t] || !cfg::g.item_enabled[id]) return;
            if (!item_relevant(id, a)) return;

            FVector rel = a->RootComponent->RelativeLocation;
            double dx = rel.X - cam.x, dy = rel.Y - cam.y, dz = rel.Z - cam.z;
            double d2 = dx*dx + dy*dy + dz*dz;
            if (d2 > maxd * maxd) return;
            float dist = (float)sqrt(d2) / 100.f;

            float height = 60.f, ratio = 0.9f;
            if (t == cfg::player || t == cfg::monster) { height = 180.f; ratio = 0.45f; }
            else if (t == cfg::projectile)             { height = 30.f;  ratio = 1.f; }

            ImVec2 center, feet, head;
            if (!project(m, rel.X, rel.Y, rel.Z,                center)) return;
            if (!project(m, rel.X, rel.Y, rel.Z - height * .5f, feet))   return;
            if (!project(m, rel.X, rel.Y, rel.Z + height * .5f, head))   return;

            float bh = feet.y - head.y;
            if (bh < 1.f) return;
            float bw = bh * ratio;
            float cx = center.x, top = head.y, bot = feet.y;
            ImVec2 tl{cx - bw*.5f, top}, br{cx + bw*.5f, bot};

            ImVec4 cv = cfg::g.item_custom_color[id] ? cfg::g.item_color[id] : cfg::g.type_color[t];
            ImU32 col = ImGui::GetColorU32(cv);

            if (cfg::g.item_tracer[id])
            {
                ImU32 tc = ImGui::GetColorU32(cfg::g.item_tracer_color[id]);
                dl->AddLine({scr_mid, scr_bot}, {cx, bot}, tc, 1.2f);
            }

            if (cfg::g.draw_box)
            {
                if (cfg::g.type_corner[t])
                {
                    float lx = bw * .28f, ly = bh * .28f;
                    dl->AddLine(tl,            {tl.x+lx, tl.y},   col, 1.5f);
                    dl->AddLine(tl,            {tl.x, tl.y+ly},   col, 1.5f);
                    dl->AddLine({br.x, tl.y},  {br.x-lx, tl.y},  col, 1.5f);
                    dl->AddLine({br.x, tl.y},  {br.x, tl.y+ly},  col, 1.5f);
                    dl->AddLine({tl.x, br.y},  {tl.x+lx, br.y},  col, 1.5f);
                    dl->AddLine({tl.x, br.y},  {tl.x, br.y-ly},  col, 1.5f);
                    dl->AddLine(br,            {br.x-lx, br.y},   col, 1.5f);
                    dl->AddLine(br,            {br.x, br.y-ly},   col, 1.5f);
                }
                else dl->AddRect(tl, br, col, 0.f, 0, 1.5f);
            }

            if (cfg::g.draw_health && (t == cfg::player || t == cfg::monster))
            {
                float hp = 1.f;
                if (t == cfg::player)
                {
                    double cur = 0, mx = 0;
                    if (rd(reinterpret_cast<const std::uint8_t*>(a), sdk::player::Health, cur) &&
                        rd(reinterpret_cast<const std::uint8_t*>(a), sdk::player::Max_Health, mx) && mx > 0)
                        hp = (float)std::clamp(cur / mx, 0.0, 1.0);
                }
                else
                {
                    double cur = 0, mx = 0; const std::uint8_t* md = nullptr;
                    if (rd(reinterpret_cast<const std::uint8_t*>(a), sdk::monster::Health, cur))
                    {
                        if (rd(reinterpret_cast<const std::uint8_t*>(a), sdk::monster::MonsterData, md) && ok_ptr(md))
                            rd(md, sdk::monster_data::Health, mx);
                        if (mx > 0) hp = (float)std::clamp(cur / mx, 0.0, 1.0);
                    }
                }
                float bx = tl.x - 5.f;
                dl->AddRectFilled({bx-1, top-1}, {bx+3, bot+1}, IM_COL32(0,0,0,180));
                float fill = top + (bot - top) * (1.f - hp);
                ImU32 hc = IM_COL32((int)(255*(1-hp)), (int)(255*hp), 0, 255);
                dl->AddRectFilled({bx, fill}, {bx+2, bot}, hc);
            }

            if (cfg::g.draw_name)
            {
                auto* nm = cfg::g_items[id].label;
                auto ts = ImGui::CalcTextSize(nm);
                dl->AddText({cx - ts.x*.5f, top - 14.f}, col, nm);
            }
            if (cfg::g.draw_distance)
            {
                char ds[32]; snprintf(ds, sizeof(ds), "[%.0fm]", dist);
                auto ts = ImGui::CalcTextSize(ds);
                dl->AddText({cx - ts.x*.5f, bot + 2.f}, txt_col, ds);
            }
        };

        if (ok_ptr(world->PersistentLevel))
        {
            auto& as = world->PersistentLevel->Actors;
            for (int i = 0; i < as.Num(); ++i) if (as.IsValidIndex(i)) draw_actor(as[i]);
        }
        auto& lv = world->Levels;
        for (int i = 0; i < lv.Num(); ++i)
        {
            if (!lv.IsValidIndex(i) || !ok_ptr(lv[i]) || lv[i] == world->PersistentLevel) continue;
            auto& as = lv[i]->Actors;
            for (int j = 0; j < as.Num(); ++j) if (as.IsValidIndex(j)) draw_actor(as[j]);
        }
    }
}
