/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Direct3D 12 Present while the queue waits on a fence the CPU signals later
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include "d3d12_apitest.h"

struct present_call
{
    IDXGISwapChain3 *chain;
    UINT interval;
    UINT flags;
    HRESULT hr;
};

static DWORD WINAPI PresentThread(void *argument)
{
    struct present_call *call = static_cast<struct present_call *>(argument);

    call->hr = call->chain->Present(call->interval, call->flags);
    call->chain->Release();
    return 0;
}

/* The call is the thread's: it holds its own reference on the chain until Present has returned */
static struct present_call *StartPresent(IDXGISwapChain3 *chain, UINT interval, UINT flags, HANDLE *thread)
{
    struct present_call *call = static_cast<struct present_call *>(HeapAlloc(GetProcessHeap(), 0, sizeof(*call)));

    *thread = NULL;
    if (!call)
        return NULL;
    call->chain = chain;
    chain->AddRef();
    call->interval = interval;
    call->flags = flags;
    call->hr = E_FAIL;
    *thread = CreateThread(NULL, 0, PresentThread, call, 0, NULL);
    if (!*thread)
    {
        chain->Release();
        HeapFree(GetProcessHeap(), 0, call);
        return NULL;
    }
    return call;
}

static BOOL PresentBeforeSignal(IDXGISwapChain3 *chain, UINT interval, UINT flags, ID3D12Fence *fence, UINT64 value,
                                UINT frame, HRESULT *result)
{
    struct present_call *call;
    HANDLE thread;
    BOOL returned;
    HRESULT hr;

    *result = E_FAIL;
    call = StartPresent(chain, interval, flags, &thread);
    ok(call != NULL, "Frame %u: CreateThread: %lu\n", frame, GetLastError());
    if (!call)
    {
        fence->Signal(value);
        return FALSE;
    }
    returned = WaitForSingleObject(thread, D3D12_TEST_BUDGET) == WAIT_OBJECT_0;
    ok(returned, "Frame %u: Present(%u, %#x) waited for a fence only the caller signals after it returns\n", frame,
       interval, flags);
    ok(fence->GetCompletedValue() < value, "Frame %u: fence completed at %I64u before the CPU signaled it\n", frame,
       fence->GetCompletedValue());
    hr = fence->Signal(value);
    ok(hr == S_OK, "Frame %u: Signal %#lx\n", frame, hr);
    if (!returned)
        ok(WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0, "Frame %u: Present never returned after the signal\n",
           frame);
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    *result = call->hr;
    HeapFree(GetProcessHeap(), 0, call);
    return returned;
}

static void TestGatedFrames(struct d3d12_test_context *context, IDXGISwapChain3 *chain, UINT interval, UINT flags,
                            UINT frames)
{
    HRESULT result = E_FAIL;
    ID3D12Fence *fence = NULL;
    UINT index, frame;
    HRESULT hr;

    hr = context->device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence),
                                      reinterpret_cast<void **>(&fence));
    ok(hr == S_OK && fence, "CreateFence %#lx\n", hr);
    if (!fence)
        return;

    for (frame = 1; frame <= frames; ++frame)
    {
        index = chain->GetCurrentBackBufferIndex();
        hr = context->queue->Wait(fence, frame);
        ok(hr == S_OK, "Frame %u: Wait %#lx\n", frame, hr);
        PresentBeforeSignal(chain, interval, flags, fence, frame, frame, &result);
        ok(d3d12_test_wait_queue(context->device, context->queue, D3D12_TEST_BUDGET),
           "Frame %u: the queue never drained\n", frame);
        ok(result == S_OK, "Frame %u: Present(%u, %#x) %#lx\n", frame, interval, flags, result);
        ok(chain->GetCurrentBackBufferIndex() == (index + 1) % 2, "Frame %u: back buffer %u, expected %u\n", frame,
           chain->GetCurrentBackBufferIndex(), (index + 1) % 2);
    }
    fence->Release();
}

START_TEST(presentwait)
{
    struct d3d12_test_context context;
    DXGI_SWAP_CHAIN_DESC desc = {};
    IDXGISwapChain3 *chain3 = NULL;
    IDXGISwapChain *chain = NULL;
    IDXGIFactory *factory = NULL;
    HWND window;
    HRESULT hr;

    if (!d3d12_test_init(&context))
    {
        skip("No D3D12 device\n");
        return;
    }
    hr = context.list->Close();
    ok(hr == S_OK, "Close the initial list: %#lx\n", hr);
    hr = CreateDXGIFactory1(__uuidof(IDXGIFactory), reinterpret_cast<void **>(&factory));
    ok(hr == S_OK && factory, "CreateDXGIFactory1: %#lx\n", hr);
    window = CreateWindowExW(WS_EX_NOACTIVATE, L"STATIC", L"d3d12 present wait", WS_POPUP | WS_VISIBLE, 0, 0, 64, 64,
                             NULL, NULL, NULL, NULL);
    ok(window != NULL, "CreateWindow: %lu\n", GetLastError());
    if (factory && window)
    {
        desc.BufferDesc.Width = 64;
        desc.BufferDesc.Height = 64;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.OutputWindow = window;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        hr = factory->CreateSwapChain(context.queue, &desc, &chain);
        ok(hr == S_OK && chain, "CreateSwapChain %#lx\n", hr);
        if (chain)
        {
            hr = chain->QueryInterface(__uuidof(IDXGISwapChain3), reinterpret_cast<void **>(&chain3));
            ok(hr == S_OK && chain3, "QueryInterface(IDXGISwapChain3) %#lx\n", hr);
        }
        if (chain3)
        {
            TestGatedFrames(&context, chain3, 0, 0, 4);
            TestGatedFrames(&context, chain3, 1, 0, 4);
            TestGatedFrames(&context, chain3, 0, DXGI_PRESENT_DO_NOT_WAIT, 4);
            TestGatedFrames(&context, chain3, 1, DXGI_PRESENT_DO_NOT_WAIT, 4);
            chain3->Release();
        }
        if (chain)
            chain->Release();
    }
    if (window)
        DestroyWindow(window);
    if (factory)
        factory->Release();
    d3d12_test_destroy(&context);
}
