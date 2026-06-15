#include <new>
#include "game/cfg.h"

namespace cfg
{
    const ItemInfo g_items[] = {
        { "Monster_NBC_C",          monster,    "Ghost",               vchk_none },

        { "BP_MedkitPick_C",        item,       "Medkit",              vchk_none },
        { "BP_HealthPickUp_C",      item,       "Health",              vchk_none },
        { "BP_HealthPickUpFake_C",  item,       "Health (fake)",       vchk_none },
        { "BP_StunPistol_C",        item,       "Stun Pistol",         vchk_none },
        { "BP_StunBulletPickUp_C",  item,       "Stun Ammo",           vchk_none },
        { "BP_StunPistolBox_C",     item,       "Ammo Pile",           vchk_none },
        { "BP_KnifeToCounter_C",    item,       "Knife",               vchk_none },
        { "BP_ItemForTrap_C",       item,       "Trap Item",           vchk_none },
        { "BP_Crowbar_C",           item,       "Crowbar",             vchk_none },
        { "BP_EnergyDrink_C",       item,       "Energy Drink",        vchk_none },
        { "BP_LightStick_C",        item,       "Light Stick",         vchk_none },
        { "BP_1AKey_C",             item,       "Key 1A",              vchk_none },
        { "BP_2AKey_C",             item,       "Key 2A",              vchk_none },
        { "BP_ExitKey_C",           item,       "Exit Key",            vchk_none },

        { "BP_DoorOpen_C",          door,       "Door",                vchk_none },
        { "BP_DoorOpenKey_C",       door,       "Code Door",           vchk_none },
        { "BP_DoorOpenGlass_C",     door,       "Glass Door / Shards", vchk_none },
        { "BP_DoorExitKey_C",       door,       "Exit Door",           vchk_none },
        { "BP_PadlockWithDoor_C",   door,       "Padlock Door",        vchk_none },

        { "BP_Picture_C",           puzzle,     "Painting",            vchk_picture_correct },
        { "BP_PictureItem_C",       puzzle,     "Painting Cabinet",    vchk_none },
        { "BP_ItemFirst_C",         puzzle,     "Slab 1",              vchk_none },
        { "BP_ItemSecond_C",        puzzle,     "Slab 2",              vchk_none },
        { "BP_ItemLast_C",          puzzle,     "Slab 3",              vchk_none },

        { "BP_TrapForGhost_C",      trap,       "Ghost Trap",          vchk_none },
        { "BP_TrapForPlayer_C",     trap,       "Player Trap",         vchk_none },

        { "BP_MonsterProjectile_C", projectile, "Sphere",              vchk_none },
    };

    const int g_item_count = (int)(sizeof(g_items) / sizeof(g_items[0]));
    static_assert(sizeof(g_items) / sizeof(g_items[0]) <= Config::MAX_ITEMS);

    Config::Config()
    {
        for (int i = 0; i < MAX_ITEMS; ++i)
        {
            ent_type grp = (i < g_item_count) ? g_items[i].group : item;
            item_enabled[i]      = true;
            item_custom_color[i] = false;
            item_color[i]        = type_color[grp];
            item_tracer[i]       = false;
            item_tracer_color[i] = {1, 1, 1, 1};
        }
    }

    // placement new бо CRT не факт що відпрацює при manual-map
    alignas(Config) static unsigned char g_buf[sizeof(Config)];
    Config& g = *reinterpret_cast<Config*>(g_buf);

    void init_config() { ::new (static_cast<void*>(g_buf)) Config(); }
}
