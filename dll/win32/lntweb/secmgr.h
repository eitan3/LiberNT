/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Host security manager of an HTML document
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#pragma once

#include <ole2.h>
#include <urlmon.h>
#include <mshtml.h>

namespace lntweb
{

class HostSecurityManager final : public IInternetHostSecurityManager
{
public:
    explicit HostSecurityManager(IHTMLDocument2 *Document);

    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP GetSecurityId(BYTE *SecurityId, DWORD *Size, DWORD_PTR Reserved) override;
    STDMETHODIMP ProcessUrlAction(DWORD Action, BYTE *Policy, DWORD PolicySize, BYTE *Context, DWORD ContextSize,
                                  DWORD Flags, DWORD Reserved) override;
    STDMETHODIMP QueryCustomPolicy(REFGUID Key, BYTE **Policy, DWORD *PolicySize, BYTE *Context, DWORD ContextSize,
                                   DWORD Reserved) override;

    void Detach();

private:
    ~HostSecurityManager() = default;

    HRESULT UrlManager(IInternetSecurityManager **Manager, BSTR *Url);

    LONG m_Refs = 1;
    IHTMLDocument2 *m_Document;
};

}
