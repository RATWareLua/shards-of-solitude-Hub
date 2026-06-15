// хук dxgi present для d3d11/d3d12
// черга команд для dx12 ловиться через ExecuteCommandLists (vtable[10])

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_dx12.h"
#include "imgui_impl_win32.h"

#include <Windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include "MinHook.h"

#include "hook/dxgi_hook.h"
#include "menu/menu.h"
#include "game/cfg.h"
#include "game/esp.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

typedef HRESULT(WINAPI* Present_t)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(WINAPI* ResizeBuffers_t)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
typedef void(STDMETHODCALLTYPE* ExecuteCommandLists_t)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);

static Present_t             o_Present = nullptr;
static ResizeBuffers_t       o_ResizeBuffers = nullptr;
static ExecuteCommandLists_t o_ExecuteCommandLists = nullptr;

static void* g_present_target = nullptr;
static void* g_resize_target  = nullptr;
static void* g_ecl_target     = nullptr;

static WNDPROC g_oWndProc = nullptr;
static HWND    g_hwnd     = nullptr;
static bool    g_dx12     = false;
static bool    g_ready    = false;

// синхронізація анлоаду: g_render_cs щоб present не летів поки ми все чистимо
static volatile bool    g_unloading = false;
static CRITICAL_SECTION g_render_cs;
static bool             g_cs_ok = false;

static ID3D12CommandQueue* g_cmd_queue = nullptr;

// --- d3d11 ---
static ID3D11Device*           g_d11_dev = nullptr;
static ID3D11DeviceContext*    g_d11_ctx = nullptr;
static ID3D11RenderTargetView* g_d11_rtv = nullptr;

// --- d3d12 ---
static const UINT BACK_BUF_MAX = 8;
static ID3D12Device*              g_d12_dev      = nullptr;
static ID3D12DescriptorHeap*      g_d12_rtv_heap = nullptr;
static ID3D12DescriptorHeap*      g_d12_srv_heap = nullptr;
static ID3D12GraphicsCommandList* g_d12_cmdl     = nullptr;
static UINT                       g_d12_bufs     = 0;

struct FrameCtx {
    ID3D12CommandAllocator*     alloc   = nullptr;
    ID3D12Resource*             rt      = nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE rt_desc {};
    ID3D12Fence*                fence       = nullptr;
    UINT64                      fence_val   = 0;
    HANDLE                      fence_event = nullptr;
};
static FrameCtx g_frames[BACK_BUF_MAX]{};

// srv аллокатор для imgui dx12 (простий free-list)
static const UINT SRV_SIZE = 64;
struct SrvAlloc
{
    ID3D12DescriptorHeap* heap = nullptr;
    UINT inc = 0, used = 0;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu0{};
    D3D12_GPU_DESCRIPTOR_HANDLE gpu0{};
    UINT pool[SRV_SIZE]{};
    UINT pool_n = 0;

    void init(ID3D12DescriptorHeap* h, ID3D12Device* dev)
    {
        heap = h;
        inc = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        cpu0 = h->GetCPUDescriptorHandleForHeapStart();
        gpu0 = h->GetGPUDescriptorHandleForHeapStart();
        used = 0; pool_n = 0;
    }
    void alloc(D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu)
    {
        UINT idx;
        if (pool_n > 0)           idx = pool[--pool_n];
        else if (used < SRV_SIZE) idx = used++;
        else                      idx = SRV_SIZE - 1;
        cpu->ptr = cpu0.ptr + (SIZE_T)idx * inc;
        gpu->ptr = gpu0.ptr + (UINT64)idx * inc;
    }
    void free(D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE)
    {
        pool[pool_n++] = (UINT)((cpu.ptr - cpu0.ptr) / inc);
    }
};
static SrvAlloc g_srv;

static void srv_alloc_cb(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* c, D3D12_GPU_DESCRIPTOR_HANDLE* g)
{ g_srv.alloc(c, g); }
static void srv_free_cb(ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE c, D3D12_GPU_DESCRIPTOR_HANDLE g)
{ g_srv.free(c, g); }

// -------------------------------------------------------

static LRESULT CALLBACK hk_WndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp)
{
    if (cfg::g.menu_open)
    {
        ImGui_ImplWin32_WndProcHandler(hw, msg, wp, lp);
        switch (msg)
        {
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP:
            case WM_MOUSEWHEEL:  case WM_MOUSEMOVE:
            case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
            case WM_CHAR: case WM_SETCURSOR:
                return TRUE;
        }
    }
    return CallWindowProcW(g_oWndProc, hw, msg, wp, lp);
}

static void begin_frame()
{
    if (GetForegroundWindow() == g_hwnd && (GetAsyncKeyState(VK_INSERT) & 1))
        cfg::g.menu_open = !cfg::g.menu_open;

    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    ImGui::GetIO().MouseDrawCursor = cfg::g.menu_open;

    game::esp::run();
    if (cfg::g.menu_open) menu::draw();

    ImGui::Render();
}

// --- d3d11 ---

static void d11_create_rtv(IDXGISwapChain* sc)
{
    ID3D11Texture2D* bb = nullptr;
    if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) && bb)
    {
        g_d11_dev->CreateRenderTargetView(bb, nullptr, &g_d11_rtv);
        bb->Release();
    }
}

static bool d11_init(IDXGISwapChain* sc)
{
    if (FAILED(sc->GetDevice(__uuidof(ID3D11Device), (void**)&g_d11_dev)) || !g_d11_dev)
        return false;
    g_d11_dev->GetImmediateContext(&g_d11_ctx);

    DXGI_SWAP_CHAIN_DESC sd{}; sc->GetDesc(&sd);
    g_hwnd = sd.OutputWindow;
    d11_create_rtv(sc);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_d11_dev, g_d11_ctx);
    g_oWndProc = (WNDPROC)SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)hk_WndProc);
    return true;
}

static void d11_render(IDXGISwapChain* sc)
{
    if (!g_d11_rtv) { d11_create_rtv(sc); if (!g_d11_rtv) return; }
    ImGui_ImplDX11_NewFrame();
    begin_frame();
    g_d11_ctx->OMSetRenderTargets(1, &g_d11_rtv, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

// --- d3d12 ---

static void d12_cleanup()
{
    if (g_d12_cmdl) { g_d12_cmdl->Release(); g_d12_cmdl = nullptr; }
    for (UINT i = 0; i < BACK_BUF_MAX; ++i)
    {
        auto& fr = g_frames[i];
        if (fr.fence && fr.fence_event && fr.fence->GetCompletedValue() < fr.fence_val)
        {
            fr.fence->SetEventOnCompletion(fr.fence_val, fr.fence_event);
            WaitForSingleObject(fr.fence_event, INFINITE);
        }
        if (fr.fence_event) { CloseHandle(fr.fence_event); fr.fence_event = nullptr; }
        if (fr.fence)       { fr.fence->Release();         fr.fence       = nullptr; }
        if (fr.rt)          { fr.rt->Release();            fr.rt          = nullptr; }
        if (fr.alloc)       { fr.alloc->Release();         fr.alloc       = nullptr; }
        fr.fence_val = 0;
    }
    if (g_d12_rtv_heap) { g_d12_rtv_heap->Release(); g_d12_rtv_heap = nullptr; }
    if (g_d12_srv_heap) { g_d12_srv_heap->Release(); g_d12_srv_heap = nullptr; }
    if (g_d12_dev)      { g_d12_dev->Release();      g_d12_dev      = nullptr; }
    g_d12_bufs = 0;
}

static bool d12_init(IDXGISwapChain* sc)
{
    if (!g_cmd_queue) return false;

    d12_cleanup();

    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(sc->QueryInterface(__uuidof(IDXGISwapChain3), (void**)&sc3)) || !sc3)
        return false;

    if (FAILED(sc3->GetDevice(__uuidof(ID3D12Device), (void**)&g_d12_dev)) || !g_d12_dev)
    { sc3->Release(); return false; }

    DXGI_SWAP_CHAIN_DESC sd{}; sc3->GetDesc(&sd);
    g_hwnd = sd.OutputWindow;
    g_d12_bufs = sd.BufferCount > BACK_BUF_MAX ? BACK_BUF_MAX : sd.BufferCount;

    // rtv heap
    {
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        hd.NumDescriptors = BACK_BUF_MAX;
        if (FAILED(g_d12_dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&g_d12_rtv_heap)))
        { sc3->Release(); return false; }

        UINT inc = g_d12_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        auto h = g_d12_rtv_heap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < g_d12_bufs; ++i)
        {
            g_frames[i].rt_desc = h;
            h.ptr += inc;
            g_d12_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void**)&g_frames[i].alloc);
            sc3->GetBuffer(i, __uuidof(ID3D12Resource), (void**)&g_frames[i].rt);
            if (g_frames[i].rt)
                g_d12_dev->CreateRenderTargetView(g_frames[i].rt, nullptr, g_frames[i].rt_desc);
            g_d12_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void**)&g_frames[i].fence);
            g_frames[i].fence_val = 0;
            g_frames[i].fence_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        }
    }

    // srv heap
    {
        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors = SRV_SIZE;
        hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (FAILED(g_d12_dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&g_d12_srv_heap)))
        { sc3->Release(); return false; }
        g_srv.init(g_d12_srv_heap, g_d12_dev);
    }

    g_d12_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_frames[0].alloc, nullptr,
                                 __uuidof(ID3D12GraphicsCommandList), (void**)&g_d12_cmdl);
    g_d12_cmdl->Close();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(g_hwnd);

    ImGui_ImplDX12_InitInfo info{};
    info.Device = g_d12_dev;
    info.CommandQueue = g_cmd_queue;
    info.NumFramesInFlight = g_d12_bufs;
    info.RTVFormat = sd.BufferDesc.Format;
    info.SrvDescriptorHeap = g_d12_srv_heap;
    info.SrvDescriptorAllocFn = srv_alloc_cb;
    info.SrvDescriptorFreeFn  = srv_free_cb;
    ImGui_ImplDX12_Init(&info);

    g_oWndProc = (WNDPROC)SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)hk_WndProc);
    sc3->Release();
    return true;
}

static void d12_render(IDXGISwapChain* sc)
{
    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(sc->QueryInterface(__uuidof(IDXGISwapChain3), (void**)&sc3)) || !sc3) return;
    UINT idx = sc3->GetCurrentBackBufferIndex();
    sc3->Release();
    if (idx >= g_d12_bufs) return;

    auto& fr = g_frames[idx];
    if (!fr.alloc || !fr.rt) return;

    ImGui_ImplDX12_NewFrame();
    begin_frame();

    if (fr.fence && fr.fence_event && fr.fence->GetCompletedValue() < fr.fence_val)
    {
        fr.fence->SetEventOnCompletion(fr.fence_val, fr.fence_event);
        WaitForSingleObject(fr.fence_event, INFINITE);
    }
    fr.alloc->Reset();

    D3D12_RESOURCE_BARRIER bar{};
    bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition.pResource   = fr.rt;
    bar.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    bar.Transition.StateAfter  = D3D12_RESOURCE_STATE_RENDER_TARGET;

    g_d12_cmdl->Reset(fr.alloc, nullptr);
    g_d12_cmdl->ResourceBarrier(1, &bar);
    g_d12_cmdl->OMSetRenderTargets(1, &fr.rt_desc, FALSE, nullptr);
    g_d12_cmdl->SetDescriptorHeaps(1, &g_d12_srv_heap);

    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), g_d12_cmdl);

    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    bar.Transition.StateAfter  = D3D12_RESOURCE_STATE_PRESENT;
    g_d12_cmdl->ResourceBarrier(1, &bar);
    g_d12_cmdl->Close();

    ID3D12CommandList* lists[] = { g_d12_cmdl };
    g_cmd_queue->ExecuteCommandLists(1, lists);

    if (fr.fence) { ++fr.fence_val; g_cmd_queue->Signal(fr.fence, fr.fence_val); }
}

// --- hooks ---

static HRESULT WINAPI hk_Present(IDXGISwapChain* sc, UINT sync, UINT flags)
{
    if (g_unloading)
        return o_Present(sc, sync, flags);

    EnterCriticalSection(&g_render_cs);
    if (g_unloading) { LeaveCriticalSection(&g_render_cs); return o_Present(sc, sync, flags); }

    if (!g_ready)
    {
        ID3D12Device* tmp = nullptr;
        if (SUCCEEDED(sc->GetDevice(__uuidof(ID3D12Device), (void**)&tmp)) && tmp)
        {
            tmp->Release();
            g_dx12 = true;
            if (d12_init(sc)) g_ready = true;
        }
        else if (d11_init(sc))
        {
            g_dx12 = false;
            g_ready = true;
        }
        if (!g_ready) { LeaveCriticalSection(&g_render_cs); return o_Present(sc, sync, flags); }
    }

    g_dx12 ? d12_render(sc) : d11_render(sc);

    LeaveCriticalSection(&g_render_cs);
    return o_Present(sc, sync, flags);
}

static HRESULT WINAPI hk_ResizeBuffers(IDXGISwapChain* sc, UINT bc, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags)
{
    if (!g_ready || g_unloading)
        return o_ResizeBuffers(sc, bc, w, h, fmt, flags);

    if (g_dx12)
    {
        for (UINT i = 0; i < g_d12_bufs; ++i)
            if (g_frames[i].rt) { g_frames[i].rt->Release(); g_frames[i].rt = nullptr; }
        HRESULT hr = o_ResizeBuffers(sc, bc, w, h, fmt, flags);
        IDXGISwapChain3* sc3 = nullptr;
        if (SUCCEEDED(sc->QueryInterface(__uuidof(IDXGISwapChain3), (void**)&sc3)) && sc3)
        {
            DXGI_SWAP_CHAIN_DESC sd{}; sc3->GetDesc(&sd);
            UINT cnt = sd.BufferCount > BACK_BUF_MAX ? BACK_BUF_MAX : sd.BufferCount;

            // додаємо нові слоти якщо кількість виросла
            UINT rtv_inc = g_d12_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
            for (UINT i = g_d12_bufs; i < cnt; ++i)
            {
                g_frames[i].rt_desc.ptr = g_d12_rtv_heap->GetCPUDescriptorHandleForHeapStart().ptr + (SIZE_T)i * rtv_inc;
                g_d12_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                    __uuidof(ID3D12CommandAllocator), (void**)&g_frames[i].alloc);
                g_d12_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE,
                    __uuidof(ID3D12Fence), (void**)&g_frames[i].fence);
                g_frames[i].fence_val = 0;
                g_frames[i].fence_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            }
            for (UINT i = cnt; i < g_d12_bufs; ++i)
            {
                auto& fr = g_frames[i];
                if (fr.alloc)       { fr.alloc->Release();       fr.alloc       = nullptr; }
                if (fr.fence)       { fr.fence->Release();       fr.fence       = nullptr; }
                if (fr.fence_event) { CloseHandle(fr.fence_event); fr.fence_event = nullptr; }
            }
            g_d12_bufs = cnt;

            for (UINT i = 0; i < g_d12_bufs; ++i)
            {
                sc3->GetBuffer(i, __uuidof(ID3D12Resource), (void**)&g_frames[i].rt);
                if (g_frames[i].rt)
                    g_d12_dev->CreateRenderTargetView(g_frames[i].rt, nullptr, g_frames[i].rt_desc);
            }
            sc3->Release();
        }
        return hr;
    }

    if (g_d11_rtv) { g_d11_rtv->Release(); g_d11_rtv = nullptr; }
    HRESULT hr = o_ResizeBuffers(sc, bc, w, h, fmt, flags);
    d11_create_rtv(sc);
    return hr;
}

static void STDMETHODCALLTYPE hk_ECL(ID3D12CommandQueue* q, UINT n, ID3D12CommandList* const* lists)
{
    if (!g_cmd_queue && q && !g_unloading)
    {
        auto desc = q->GetDesc();
        if (desc.Type == D3D12_COMMAND_LIST_TYPE_DIRECT)
            g_cmd_queue = q;
    }
    o_ExecuteCommandLists(q, n, lists);
}

// --- public ---

namespace hook
{
    bool init()
    {
        cfg::init_config();

        InitializeCriticalSection(&g_render_cs);
        g_cs_ok = true;

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"sos_tmp";
        RegisterClassExW(&wc);
        HWND tmp = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW,
                                   0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
        if (!tmp) { UnregisterClassW(wc.lpszClassName, wc.hInstance); return false; }

        // vtable dx12 command queue -> ExecuteCommandLists
        {
            ID3D12Device* d = nullptr;
            if (SUCCEEDED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), (void**)&d)) && d)
            {
                D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
                ID3D12CommandQueue* q = nullptr;
                if (SUCCEEDED(d->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), (void**)&q)) && q)
                {
                    void** vt = *reinterpret_cast<void***>(q);
                    g_ecl_target = vt[10];
                    q->Release();
                }
                d->Release();
            }
        }

        // vtable swapchain -> Present + ResizeBuffers
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 1;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = tmp;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_11_0 };
        ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr; IDXGISwapChain* sc = nullptr;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                                    fl, 1, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);
        if (FAILED(hr) || !sc)
        {
            DestroyWindow(tmp); UnregisterClassW(wc.lpszClassName, wc.hInstance);
            return false;
        }

        void** vt = *reinterpret_cast<void***>(sc);
        void* fn_present = vt[8];
        void* fn_resize  = vt[13];

        sc->Release(); ctx->Release(); dev->Release();
        DestroyWindow(tmp); UnregisterClassW(wc.lpszClassName, wc.hInstance);

        bool ok = false;
        if (MH_CreateHook(fn_present, (void*)&hk_Present, (void**)&o_Present) == MH_OK &&
            MH_EnableHook(fn_present) == MH_OK)
        { g_present_target = fn_present; ok = true; }

        if (MH_CreateHook(fn_resize, (void*)&hk_ResizeBuffers, (void**)&o_ResizeBuffers) == MH_OK &&
            MH_EnableHook(fn_resize) == MH_OK)
            g_resize_target = fn_resize;

        if (g_ecl_target &&
            MH_CreateHook(g_ecl_target, (void*)&hk_ECL, (void**)&o_ExecuteCommandLists) == MH_OK)
            MH_EnableHook(g_ecl_target);

        return ok;
    }

    void shutdown()
    {
        if (g_cs_ok)
        {
            EnterCriticalSection(&g_render_cs);
            g_unloading = true;
            LeaveCriticalSection(&g_render_cs);
        }
        else g_unloading = true;

        if (g_present_target) MH_DisableHook(g_present_target);
        if (g_resize_target)  MH_DisableHook(g_resize_target);
        if (g_ecl_target)     MH_DisableHook(g_ecl_target);

        // злити фрейм що міг залетіти між прапорцем і відключенням хуків
        if (g_cs_ok) { EnterCriticalSection(&g_render_cs); LeaveCriticalSection(&g_render_cs); }

        if (g_hwnd && g_oWndProc)
            SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)g_oWndProc);

        if (g_ready)
        {
            if (g_dx12) ImGui_ImplDX12_Shutdown();
            else        ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
        }

        d12_cleanup();

        if (g_d11_rtv) { g_d11_rtv->Release(); g_d11_rtv = nullptr; }
        if (g_d11_ctx) { g_d11_ctx->Release(); g_d11_ctx = nullptr; }
        if (g_d11_dev) { g_d11_dev->Release(); g_d11_dev = nullptr; }

        if (g_cs_ok) { DeleteCriticalSection(&g_render_cs); g_cs_ok = false; }
    }
}
