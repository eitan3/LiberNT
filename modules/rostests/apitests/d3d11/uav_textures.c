/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Unordered access bindings on textures of every R8G8B8A8 format
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#define COBJMACROS
#include <apitest.h>
#include <d3d11.h>

static const DXGI_FORMAT Formats[] =
{
    DXGI_FORMAT_R8G8B8A8_TYPELESS,
    DXGI_FORMAT_R8G8B8A8_UNORM,
    DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
    DXGI_FORMAT_R8G8B8A8_UINT,
};

static ID3D11Resource *CreateTexture(ID3D11Device *device, BOOL volume, DXGI_FORMAT format, HRESULT *hr)
{
    ID3D11Texture2D *texture2d = (ID3D11Texture2D *)(ULONG_PTR)0xdeadbeef;
    ID3D11Texture3D *texture3d = (ID3D11Texture3D *)(ULONG_PTR)0xdeadbeef;

    if (!volume)
    {
        D3D11_TEXTURE2D_DESC desc = {64, 64, 1, 1, format, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, 0};

        *hr = ID3D11Device_CreateTexture2D(device, &desc, NULL, &texture2d);
        return SUCCEEDED(*hr) ? (ID3D11Resource *)texture2d : NULL;
    }
    else
    {
        D3D11_TEXTURE3D_DESC desc = {64, 64, 1, 1, format, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, 0};

        *hr = ID3D11Device_CreateTexture3D(device, &desc, NULL, &texture3d);
        return SUCCEEDED(*hr) ? (ID3D11Resource *)texture3d : NULL;
    }
}

START_TEST(uav_textures)
{
    static const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    D3D11_UNORDERED_ACCESS_VIEW_DESC view;
    ID3D11UnorderedAccessView *uav;
    ID3D11Resource *texture;
    ID3D11Device *device = NULL;
    ULONG i, volume;
    HRESULT hr;

    hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &level, 1, D3D11_SDK_VERSION, &device, NULL, NULL);
    if (FAILED(hr))
    {
        skip("no feature level 11_0 device: %#lx\n", hr);
        return;
    }

    for (volume = 0; volume < 2; ++volume)
    {
        for (i = 0; i < ARRAYSIZE(Formats); ++i)
        {
            texture = CreateTexture(device, volume, Formats[i], &hr);
            ok(hr == S_OK, "%s format %u: CreateTexture returned %#lx\n", volume ? "3D" : "2D", Formats[i], hr);
            if (texture)
                ID3D11Resource_Release(texture);
        }
    }

    texture = CreateTexture(device, FALSE, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, &hr);
    if (texture)
    {
        memset(&view, 0, sizeof(view));
        view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        view.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
        uav = (ID3D11UnorderedAccessView *)(ULONG_PTR)0xdeadbeef;
        hr = ID3D11Device_CreateUnorderedAccessView(device, texture, &view, &uav);
        ok(hr == E_INVALIDARG, "UNORM view of an sRGB texture: %#lx\n", hr);
        ok(uav == NULL, "UNORM view of an sRGB texture: %p\n", uav);
        if (SUCCEEDED(hr) && uav)
            ID3D11UnorderedAccessView_Release(uav);
        ID3D11Resource_Release(texture);
    }

    ok(ID3D11Device_Release(device) == 0, "device still referenced\n");
}
