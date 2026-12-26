#include "platform/code_hook.hh"

#include <windows.h>

#include <MinHook.h>

#include <format>

#include "platform/log.hh"

namespace sos::platform {

bool hook_code(std::string_view name, void* target, void* detour, void** original) {
  MH_STATUS status = MH_CreateHook(target, detour, original);
  if (status == MH_OK) status = MH_EnableHook(target);
  if (status != MH_OK) log(std::format("hook {}: {}", name, MH_StatusToString(status)));
  return status == MH_OK;
}

bool swap_pointer(void** cell, void* expected, void* replacement) {
  DWORD before = 0;
  if (*cell != expected || VirtualProtect(cell, sizeof(void*), PAGE_READWRITE, &before) == 0) return false;
  const bool changed = InterlockedCompareExchangePointer(cell, replacement, expected) == expected;
  VirtualProtect(cell, sizeof(void*), before, &before);
  return changed;
}

}  // namespace sos::platform
