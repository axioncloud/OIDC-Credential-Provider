#include "pch.h"
#include "WebView2AuthDialog.h"
#include "resource.h"
#include <shellapi.h>
#include <urlmon.h>
#include <shlwapi.h>
#include <strsafe.h>

#pragma comment(lib, "urlmon.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")

CWebView2AuthDialog::CWebView2AuthDialog()
{
    m_authResult = L"";
}

CWebView2AuthDialog::~CWebView2AuthDialog()
{
}

HRESULT CWebView2AuthDialog::ShowDialog(HWND hParent, const std::wstring& authUrl, std::function<void(const std::wstring&)> onComplete)
{
    // Simple implementation without WebView2 dependency
    // For now, just open the auth URL in the default browser and simulate success
    
    // Open the URL in the default browser
    ShellExecute(hParent, L"open", authUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    
    // Show a simple message box asking user to confirm they completed authentication
    int result = MessageBox(hParent, 
        L"Please complete authentication in your browser, then click OK when finished.", 
        L"Authentication Required", 
        MB_OKCANCEL | MB_ICONINFORMATION);
    
    if (result == IDOK)
    {
        // Simulate a successful auth result
        m_authResult = L"auth_code=sample_code&state=sample_state";
        
        if (onComplete)
        {
            onComplete(m_authResult);
        }
        
        return S_OK;
    }
    else
    {
        // User cancelled
        m_authResult = L"";
        return E_ABORT;
    }
}