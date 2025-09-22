#include <windows.h>
#include <string>
#include <iostream>
#include <memory>
#include <wrl.h>
#include <WebView2.h>
#include <comdef.h>

using namespace Microsoft::WRL;

// Azure AD Configuration
const std::wstring CLIENT_ID = L"54bcbd2a-dfe0-4903-b439-e895da6a02e1";
const std::wstring TENANT_ID = L"f5db3358-0c9e-46f5-b62c-84c0eb62d112";
const std::wstring REDIRECT_URI = L"http://localhost:8080/callback";
const std::wstring SCOPE = L"openid profile email";

class OIDCCredentialProviderTestApp {
private:
    HWND m_hWnd;
    ComPtr<ICoreWebView2Controller> m_controller;
    ComPtr<ICoreWebView2> m_webView;
    std::wstring m_authCode;
    bool m_authComplete;

public:
    OIDCCredentialProviderTestApp() : m_hWnd(nullptr), m_authComplete(false) {}

    HRESULT Initialize(HWND hWnd) {
        m_hWnd = hWnd;
        return CreateWebView();
    }

    HRESULT CreateWebView() {
        // Create WebView2 Environment
        return CreateCoreWebView2EnvironmentWithOptions(
            nullptr, nullptr, nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                this, &OIDCCredentialProviderTestApp::OnEnvironmentCreated).Get());
    }

    HRESULT OnEnvironmentCreated(HRESULT result, ICoreWebView2Environment* env) {
        if (FAILED(result)) {
            std::wcout << L"Failed to create WebView2 environment: " << std::hex << result << std::endl;
            return result;
        }

        // Create WebView2 Controller
        return env->CreateCoreWebView2Controller(m_hWnd,
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                this, &OIDCCredentialProviderTestApp::OnControllerCreated).Get());
    }

    HRESULT OnControllerCreated(HRESULT result, ICoreWebView2Controller* controller) {
        if (FAILED(result)) {
            std::wcout << L"Failed to create WebView2 controller: " << std::hex << result << std::endl;
            return result;
        }

        m_controller = controller;
        m_controller->get_CoreWebView2(&m_webView);

        // Size the WebView2 to fill the parent window
        RECT bounds;
        GetClientRect(m_hWnd, &bounds);
        m_controller->put_Bounds(bounds);

        // Set up navigation event handler
        m_webView->add_NavigationStarting(
            Callback<ICoreWebView2NavigationStartingEventHandler>(
                this, &OIDCCredentialProviderTestApp::OnNavigationStarting).Get(),
            nullptr);

        // Start authentication
        return StartAuthentication();
    }

    HRESULT StartAuthentication() {
        // Build Azure AD authorization URL
        std::wstring authUrl = L"https://login.microsoftonline.com/" + TENANT_ID + L"/oauth2/v2.0/authorize?";
        authUrl += L"client_id=" + CLIENT_ID;
        authUrl += L"&response_type=code";
        authUrl += L"&redirect_uri=" + REDIRECT_URI;
        authUrl += L"&scope=" + SCOPE;
        authUrl += L"&response_mode=query";
        authUrl += L"&state=12345";

        std::wcout << L"Navigating to: " << authUrl << std::endl;
        
        // Navigate to Azure AD login
        return m_webView->Navigate(authUrl.c_str());
    }

    HRESULT OnNavigationStarting(ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) {
        LPWSTR uri;
        args->get_Uri(&uri);
        
        std::wstring url(uri);
        std::wcout << L"Navigating to: " << url << std::endl;
        CoTaskMemFree(uri);

        // Check if this is the redirect URI with authorization code
        if (url.find(REDIRECT_URI) == 0) {
            // Extract authorization code from URL
            size_t codePos = url.find(L"code=");
            if (codePos != std::wstring::npos) {
                codePos += 5; // Skip "code="
                size_t endPos = url.find(L"&", codePos);
                if (endPos == std::wstring::npos) {
                    endPos = url.length();
                }
                
                m_authCode = url.substr(codePos, endPos - codePos);
                m_authComplete = true;
                
                std::wcout << L"\n🎉 EMBEDDED AUTHENTICATION SUCCESS!" << std::endl;
                std::wcout << L"Authorization Code: " << m_authCode << std::endl;
                
                // Cancel this navigation since we got what we need
                args->put_Cancel(TRUE);
                
                // Show success message in WebView
                ShowSuccessMessage();
                
                // Close window after 3 seconds
                SetTimer(m_hWnd, 1, 3000, nullptr);
            }
        }

        return S_OK;
    }

    void ShowSuccessMessage() {
        std::wstring successHtml = L"<html><body style='font-family:Arial;text-align:center;padding:50px;background:#e8f5e8;'>";
        successHtml += L"<h1 style='color:#4CAF50;'>✅ Authentication Successful!</h1>";
        successHtml += L"<p style='font-size:18px;color:#333;'>Authorization code received successfully.</p>";
        successHtml += L"<p style='color:#666;'>This window will close automatically...</p>";
        successHtml += L"<div style='background:#f0f0f0;padding:10px;margin:20px;border-radius:5px;'>";
        successHtml += L"<strong>Code:</strong> " + m_authCode.substr(0, 20) + L"...";
        successHtml += L"</div></body></html>";

        m_webView->NavigateToString(successHtml.c_str());
    }

    void OnResize() {
        if (m_controller) {
            RECT bounds;
            GetClientRect(m_hWnd, &bounds);
            m_controller->put_Bounds(bounds);
        }
    }

    bool IsAuthComplete() const { return m_authComplete; }
    const std::wstring& GetAuthCode() const { return m_authCode; }
};

// Global instance
std::unique_ptr<OIDCCredentialProviderTestApp> g_auth;

LRESULT CALLBACK WindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_SIZE:
        if (g_auth) {
            g_auth->OnResize();
        }
        break;
    
    case WM_TIMER:
        if (wParam == 1) {
            // Close window after success
            PostQuitMessage(0);
        }
        break;
    
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    
    default:
        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    std::wcout << L"🚀 Starting Enterprise OIDC Authentication" << std::endl;
    std::wcout << L"=========================================" << std::endl;

    // Initialize COM
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Register window class
    const wchar_t CLASS_NAME[] = L"OIDCCredentialProviderTestAppWindow";
    
    WNDCLASS wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    
    RegisterClass(&wc);

    // Create window
    HWND hWnd = CreateWindowEx(
        0,
        CLASS_NAME,
        L"OIDC Credential Provider - Test App",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 600,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!hWnd) {
        std::wcout << L"❌ Failed to create window" << std::endl;
        return 1;
    }

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // Initialize WebView2 authentication
    g_auth = std::make_unique<OIDCCredentialProviderTestApp>();
    HRESULT hr = g_auth->Initialize(hWnd);
    
    if (FAILED(hr)) {
        std::wcout << L"❌ Failed to initialize WebView2: " << std::hex << hr << std::endl;
        std::wcout << L"\nMake sure WebView2 Runtime is installed!" << std::endl;
        std::wcout << L"Download from: https://developer.microsoft.com/en-us/microsoft-edge/webview2/" << std::endl;
        return 1;
    }

    std::wcout << L"✅ WebView2 initialized successfully" << std::endl;
    std::wcout << L"🌐 Loading Azure AD authentication..." << std::endl;

    // Message loop
    MSG msg = {};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (g_auth && g_auth->IsAuthComplete()) {
        std::wcout << L"\n🎉 FINAL RESULT: Authentication completed successfully!" << std::endl;
        std::wcout << L"Authorization Code: " << g_auth->GetAuthCode() << std::endl;
    }

    CoUninitialize();
    return 0;
}