#pragma once

#include "imgui.h"

namespace cfg
{
    enum ent_type { player, monster, item, door, puzzle, trap, projectile, type_count };
    enum item_vcheck { vchk_none, vchk_picture_correct };

    struct ItemInfo
    {
        const char* cls;
        ent_type    group;
        const char* label;
        item_vcheck vcheck;
    };
    extern const ItemInfo g_items[];
    extern const int      g_item_count;

    struct Config
    {
        bool menu_open = false;

        bool   esp_enabled   = true;
        bool   draw_box      = true;
        bool   draw_name     = true;
        bool   draw_distance = true;
        bool   draw_health   = true;
        ImVec4 text_color    = {1, 1, 1, 1};
        float  max_distance  = 150.f;

        bool   filter[type_count]     = { false, true, true, true, true, true, true };
        ImVec4 type_color[type_count] = {
            {1.0f, 1.0f, 1.0f, 1},   // player
            {0.0f, 1.0f, 1.0f, 1},   // monster
            {0.2f, 1.0f, 0.2f, 1},   // item
            {1.0f, 0.6f, 0.0f, 1},   // door
            {1.0f, 0.1f, 0.1f, 1},   // puzzle
            {1.0f, 0.9f, 0.0f, 1},   // trap
            {1.0f, 0.0f, 1.0f, 1},   // projectile
        };
        bool type_corner[type_count] = {};

        static constexpr int MAX_ITEMS = 64;
        bool   item_enabled[MAX_ITEMS];
        bool   item_custom_color[MAX_ITEMS];
        ImVec4 item_color[MAX_ITEMS];
        bool   item_tracer[MAX_ITEMS];
        ImVec4 item_tracer_color[MAX_ITEMS];

        Config();

        bool   ritual_enabled   = true;
        bool   ritual_show_name = true;
        bool   ritual_show_date = true;
        bool   ritual_show_code = true;
        ImVec4 ritual_color     = {1, 0.85f, 0.2f, 1};
    };

    extern Config& g;
    void init_config();
}
