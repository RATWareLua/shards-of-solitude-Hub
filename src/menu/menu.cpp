#include "menu/menu.h"
#include "game/cfg.h"
#include "imgui.h"
#include <cstdio>

namespace menu
{
    static void filter_row(const char* label, cfg::ent_type t)
    {
        ImGui::Checkbox(label, &cfg::g.filter[t]);

        char pid[64]; snprintf(pid, sizeof(pid), "cfg_%d", (int)t);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
            ImGui::OpenPopup(pid);

        ImGui::SameLine();
        ImGui::TextColored(cfg::g.type_color[t], "  [*]");

        if (ImGui::BeginPopup(pid))
        {
            ImGui::TextDisabled("%s settings", label);
            ImGui::Separator();
            ImGui::ColorEdit4("Group color", &cfg::g.type_color[t].x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
            ImGui::Checkbox("Corner box", &cfg::g.type_corner[t]);

            ImGui::SeparatorText("Items");
            ImGui::TextDisabled("C = individual color   T = tracer (+ color)");
            ImGui::BeginChild("items", ImVec2(300, 170), true);
            for (int i = 0; i < cfg::g_item_count; ++i)
            {
                if (cfg::g_items[i].group != t) continue;

                bool placeholder = (cfg::g_items[i].cls == nullptr);
                if (placeholder) ImGui::BeginDisabled();

                ImGui::PushID(i);
                ImGui::Checkbox(cfg::g_items[i].label, &cfg::g.item_enabled[i]);

                ImGui::SameLine();
                ImGui::Checkbox("C", &cfg::g.item_custom_color[i]);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("use an individual color");
                if (cfg::g.item_custom_color[i])
                {
                    ImGui::SameLine();
                    ImGui::ColorEdit4("##col", &cfg::g.item_color[i].x,
                        ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
                }

                ImGui::SameLine();
                ImGui::Checkbox("T", &cfg::g.item_tracer[i]);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("draw a tracer to this item");
                if (cfg::g.item_tracer[i])
                {
                    ImGui::SameLine();
                    ImGui::ColorEdit4("##tcol", &cfg::g.item_tracer_color[i].x,
                        ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
                }
                ImGui::PopID();

                if (placeholder) ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::EndPopup();
        }
    }

    void draw()
    {
        ImGui::SetNextWindowSize(ImVec2(340, 0), ImGuiCond_FirstUseEver);
        ImGui::Begin("SoS - Exorcism", &cfg::g.menu_open);

        if (ImGui::CollapsingHeader("ESP", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Checkbox("Enabled", &cfg::g.esp_enabled);

            ImGui::SeparatorText("Filter  (right-click a row for color / corner / tracer)");
            filter_row("Ghost / Monster",    cfg::monster);
            filter_row("Items",              cfg::item);
            filter_row("Doors",              cfg::door);
            filter_row("Plates / Paintings", cfg::puzzle);
            filter_row("Traps",              cfg::trap);
            filter_row("Projectiles",        cfg::projectile);

            ImGui::SeparatorText("Elements");
            ImGui::Checkbox("Box",        &cfg::g.draw_box);
            ImGui::Checkbox("Name",       &cfg::g.draw_name);
            ImGui::Checkbox("Distance",   &cfg::g.draw_distance);
            ImGui::Checkbox("Health bar", &cfg::g.draw_health);

            ImGui::ColorEdit4("Text color", &cfg::g.text_color.x, ImGuiColorEditFlags_NoInputs);
            ImGui::SliderFloat("Max distance", &cfg::g.max_distance, 10.f, 500.f, "%.0fm");
        }

        if (ImGui::CollapsingHeader("Ritual Hints", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Checkbox("Show window",       &cfg::g.ritual_enabled);
            ImGui::Checkbox("Show name",         &cfg::g.ritual_show_name);
            ImGui::Checkbox("Show date",         &cfg::g.ritual_show_date);
            ImGui::Checkbox("Show padlock code", &cfg::g.ritual_show_code);
            ImGui::ColorEdit4("Text color##ritual", &cfg::g.ritual_color.x, ImGuiColorEditFlags_NoInputs);
        }

        ImGui::Separator();
        ImGui::TextDisabled("INSERT = toggle menu   |   END = unload");
        ImGui::End();
    }
}
