#pragma once

#include "offsets.hpp"
#include <cstdint>
#include <string>
#include <intrin.h>

namespace game::ue5
{
    template<typename T>
    struct TArray
    {
        T* Data;
        int32_t Count;
        int32_t Capacity;

        T& operator[](int32_t i) { return Data[i]; }
        const T& operator[](int32_t i) const { return Data[i]; }
        int32_t Num() const { return Count; }
        bool IsValidIndex(int32_t i) const { return Data && i >= 0 && i < Count; }
    };

    struct FString
    {
        wchar_t* Data;
        int32_t Count;
        int32_t Capacity;
        FString() : Data(nullptr), Count(0), Capacity(0) {}
        FString(wchar_t* buf, int32_t num, int32_t cap) : Data(buf), Count(num), Capacity(cap) {}
    };

    struct FVector  { double X, Y, Z; };
    struct FRotator { double Pitch, Yaw, Roll; };

    struct FName
    {
        int32_t ComparisonIndex;
        uint32_t Number;
        bool IsNone() const { return ComparisonIndex == 0 && Number == 0; }
    };

    struct UClass;

    struct UObject
    {
        void** VTable;
        uint32_t ObjectFlags;
        int32_t InternalIndex;
        UClass* ClassPrivate;
        FName NamePrivate;
        UObject* OuterPrivate;
    };

    struct UActorComponent : UObject { char pad_28[0x98]; };
    struct USceneComponent : UActorComponent { char pad_C0[0x80]; FVector RelativeLocation; };
    struct AActor : UObject { char pad_28[0x190]; USceneComponent* RootComponent; };
    struct ULevel : UObject { char pad_28[0x78]; TArray<AActor*> Actors; };

    struct UGameInstance;
    struct UWorld : UObject
    {
        char pad_28[0x8];
        ULevel* PersistentLevel;
        char pad_38[0x190];
        TArray<ULevel*> Levels;
        char pad_1D8[0x50];
        UGameInstance* OwningGameInstance;
    };

    struct APlayerController;
    struct ULocalPlayer;

    struct UGameInstance : UObject { char pad_28[0x10]; TArray<ULocalPlayer*> LocalPlayers; };
    struct UPlayer : UObject { char pad_28[0x8]; APlayerController* PlayerController; };
    struct ULocalPlayer : UPlayer {};

    struct APlayerCameraManager;
    struct APlayerController : AActor
    {
        char pad_1C0[0x190];
        AActor* AcknowledgedPawn;
        char pad_358[0x8];
        APlayerCameraManager* PlayerCameraManager;
    };

    struct APlayerCameraManager : AActor
    {
        char pad_1C0[0x1370];
        char CameraCachePrivate[0xC80];
    };

    inline std::uintptr_t get_image_base()
    {
        const auto peb = reinterpret_cast<const std::uint8_t*>(__readgsqword(0x60));
        return *reinterpret_cast<const std::uintptr_t*>(peb + 0x10);
    }

    inline UWorld* get_world()
    {
        return *reinterpret_cast<UWorld**>(get_image_base() + ::engine::GWorld);
    }

    inline std::string fname_to_string(const FName& name)
    {
        if (name.IsNone()) return "None";
        using append_string_fn = void(*)(const FName*, FString*);
        auto fn = reinterpret_cast<append_string_fn>(get_image_base() + ::engine::AppendString);

        wchar_t buffer[1024]{};
        FString str(buffer, 0, 1024);
        fn(&name, &str);

        std::string out;
        out.reserve(str.Count > 0 ? str.Count : 0);
        for (int32_t i = 0; i < str.Count && buffer[i] != L'\0'; ++i)
            out.push_back(static_cast<char>(buffer[i]));
        return out;
    }

    inline UClass* get_super_class(const UClass* cls)
    {
        if (!cls) return nullptr;
        return *reinterpret_cast<UClass**>(reinterpret_cast<std::uintptr_t>(cls) + ::base::UStruct_SuperStruct);
    }

    inline std::string get_class_name(const UClass* cls)
    {
        if (!cls) return "None";
        auto* name = reinterpret_cast<const FName*>(reinterpret_cast<std::uintptr_t>(cls) + ::base::UObject_Name);
        return fname_to_string(*name);
    }
}
