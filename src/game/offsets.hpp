#pragma once

#include <cstdint>

// Project_Exorcism (UE5, Win64-Shipping)

namespace engine
{
    constexpr std::uint32_t GWorld       = 0x0905E5D0;
    constexpr std::uint32_t GObjects     = 0x092E62D0;
    constexpr std::uint32_t GNames       = 0x091C9C78;
    constexpr std::uint32_t ProcessEvent = 0x015AB050;
    constexpr std::uint32_t ProcessEventIdx = 76;
    constexpr std::uint32_t AppendString = 0x0138C5B0;
}

namespace base
{
    constexpr std::uint32_t UObject_Class  = 0x10;
    constexpr std::uint32_t UObject_Name   = 0x18;
    constexpr std::uint32_t UStruct_SuperStruct = 0x40;

    constexpr std::uint32_t AActor_RootComponent = 0x1B8;

    constexpr std::uint32_t USceneComponent_RelativeLocation  = 0x140;
    constexpr std::uint32_t USceneComponent_ComponentVelocity = 0x188;

    constexpr std::uint32_t ULevel_Actors = 0x0A0;

    constexpr std::uint32_t UWorld_PersistentLevel    = 0x030;
    constexpr std::uint32_t UWorld_Levels             = 0x1C8;
    constexpr std::uint32_t UWorld_OwningGameInstance = 0x228;

    constexpr std::uint32_t UGameInstance_LocalPlayers = 0x038;
    constexpr std::uint32_t UPlayer_PlayerController   = 0x030;

    constexpr std::uint32_t APlayerController_AcknowledgedPawn    = 0x350;
    constexpr std::uint32_t APlayerController_PlayerCameraManager = 0x360;

    constexpr std::uint32_t APlayerCameraManager_CameraCachePrivate = 0x1530;
    constexpr std::uint32_t APlayerCameraManager_ViewTarget         = 0x0340;

    constexpr std::uint32_t FTViewTarget_POV          = 0x0010;
    constexpr std::uint32_t FCameraCacheEntry_POV     = 0x0010;
    constexpr std::uint32_t FMinimalViewInfo_Location = 0x0000;
    constexpr std::uint32_t FMinimalViewInfo_Rotation = 0x0018;
    constexpr std::uint32_t FMinimalViewInfo_FOV      = 0x0030;
}

namespace sdk
{
    namespace player       { constexpr std::uint32_t Max_Health = 0x0758; constexpr std::uint32_t Health = 0x0760; }
    namespace monster      { constexpr std::uint32_t Health = 0x0710; constexpr std::uint32_t MonsterData = 0x0768; }
    namespace monster_data { constexpr std::uint32_t Health = 0x0030; }

    namespace pentagram
    {
        constexpr std::uint32_t Izanami     = 0x040A;
        constexpr std::uint32_t Remi        = 0x040B;
        constexpr std::uint32_t April_8     = 0x040C;
        constexpr std::uint32_t June_23     = 0x040D;
        constexpr std::uint32_t December_13 = 0x040E;
    }
    namespace padlock { constexpr std::uint32_t PadlockCode = 0x04A0; }

    namespace picture      { constexpr std::uint32_t ThisPictureIsCorrect_ = 0x02F1; }
    namespace picture_item { constexpr std::uint32_t GotItem_ = 0x02F1; }
}
