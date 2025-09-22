#pragma once

#include "pch.h"
#include <string>
#include <functional>

// For now, use simple dialog without WebView2 to avoid dependency issues
class CWebView2AuthDialog
{
public:
    CWebView2AuthDialog();
    ~CWebView2AuthDialog();

    // Simple dialog implementation
    HRESULT ShowDialog(HWND hParent, const std::wstring& authUrl, std::function<void(const std::wstring&)> onComplete);
    std::wstring GetAuthorizationResult() const { return m_authResult; }

private:
    std::wstring m_authResult;
};