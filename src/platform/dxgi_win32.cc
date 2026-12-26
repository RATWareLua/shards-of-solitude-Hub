// The ImGui backend calls this function by name, and dxgi.dll must not get into the imports of the DLL: a simple manual
// mapper resolves only libraries that every process has. So the name leads here and the call goes to the real one.
#include <windows.h>

#include <dxgi1_4.h>

#include "platform/system_library.hh"

HRESULT WINAPI CreateDXGIFactory1(REFIID type, void** factory) {
  using Function = HRESULT(WINAPI*)(REFIID, void**);
  const auto real = sos::platform::system_function<Function>(L"dxgi.dll", "CreateDXGIFactory1");
  return real != nullptr ? real(type, factory) : E_NOTIMPL;
}
