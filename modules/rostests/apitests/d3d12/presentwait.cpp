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
    HRESULT hr;
};

static DWORD WINAPI PresentThread(void *argument)
{
    struct present_call *call = static_cast<struct present_call *>(argument);

    call->hr = call->chain->Present(call->interval, 0);
    return 0;
}

static void PresentCall(void *argument)
{
    PresentThread(argument);
}

static void TestPresentBeforeSignal(struct d3d12_test_context *context, IDXGISwapChain3 *chain, UINT interval)
{
    struct present_call call = { chain, interval, E_FAIL };
    ID3D12Fence *fence = NULL;
    HANDLE thread;
    BOOL returned;
    UINT index;
    HRESULT hr;

    hr = context->device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence),
                                      reinterpret_cast<void **>(&fence));
    ok(hr == S_OK && fence, "CreateFence %#lx\n", hr);
    if (!fence)
        return;

    index = chain->GetCurrentBackBufferIndex();
    hr = context->queue->Wait(fence, 1);
    ok(hr == S_OK, "Wait %#lx\n", hr);

    thread = CreateThread(NULL, 0, PresentThread, &call, 0, NULL);
    ok(thread != NULL, "CreateThread: %lu\n", GetLastError());
    if (!thread)
    {
        fence->Signal(1);
        d3d12_test_wait_queue(context->device, context->queue, D3D12_TEST_BUDGET);
        fence->Release();
        return;
    }
    returned = WaitForSingleObject(thread, D3D12_TEST_BUDGET) == WAIT_OBJECT_0;
    ok(returned, "Present(%u, 0) waited for a fence only the caller signals after it returns\n", interval);
    ok(fence->GetCompletedValue() == 0, "Fence completed at %I64u before the CPU signaled it\n",
       fence->GetCompletedValue());

    hr = fence->Signal(1);
    ok(hr == S_OK, "Signal %#lx\n", hr);
    if (!returned)
        ok(WaitForSingleObject(thread, D3D12_TEST_BUDGET) == WAIT_OBJECT_0,
           "Present(%u, 0) never returned after the signal\n", interval);
    CloseHandle(thread);
    ok(d3d12_test_wait_queue(context->device, context->queue, D3D12_TEST_BUDGET), "The queue never drained\n");

    ok(call.hr == S_OK, "Present(%u, 0) %#lx\n", interval, call.hr);
    ok(chain->GetCurrentBackBufferIndex() == (index + 1) % 2, "Back buffer %u after Present, expected %u\n",
       chain->GetCurrentBackBufferIndex(), (index + 1) % 2);

    call.hr = E_FAIL;
    ok(d3d12_test_bounded("Present after the signal", PresentCall, &call, D3D12_TEST_BUDGET),
       "Present after the signal did not return\n");
    ok(call.hr == S_OK, "Present(%u, 0) after the signal %#lx\n", interval, call.hr);
    ok(chain->GetCurrentBackBufferIndex() == index, "Back buffer %u after the second Present, expected %u\n",
       chain->GetCurrentBackBufferIndex(), index);
    ok(d3d12_test_wait_queue(context->device, context->queue, D3D12_TEST_BUDGET), "The queue never drained\n");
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
            TestPresentBeforeSignal(&context, chain3, 0);
            TestPresentBeforeSignal(&context, chain3, 1);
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
