#include "pch.h"
#include "OIDCAuthentication.h"
#include "EnterpriseCompliance.h"
#include <strsafe.h>
#include <sddl.h>
#include <dpapi.h>

#pragma comment(lib, "wininet.lib")
#pragma comment(lib, "crypt32.lib")

COIDCAuthentication::COIDCAuthentication() :
    m_hSession(nullptr),
    m_bInitialized(FALSE),
    m_dwFailedAuthAttempts(0)
{
    InitializeCriticalSection(&m_csAuth);
    GetSystemTimeAsFileTime(&m_ftLastAuthAttempt);
}

COIDCAuthentication::~COIDCAuthentication()
{
    if (m_hSession)
    {
        WinHttpCloseHandle(m_hSession);
    }
    
    DeleteCriticalSection(&m_csAuth);
}

HRESULT COIDCAuthentication::Initialize(PCWSTR pszTenantId, PCWSTR pszClientId, PCWSTR pszClientSecret)
{
    HRESULT hr = S_OK;
    
    if (!pszTenantId || !pszClientId || !pszClientSecret)
    {
        return E_INVALIDARG;
    }
    
    EnterCriticalSection(&m_csAuth);
    
    try
    {
        m_wstrTenantId = pszTenantId;
        m_wstrClientId = pszClientId;
        
        // Encrypt and store client secret
        hr = _EncryptClientSecret(pszClientSecret, m_wstrClientSecret);
        
        if (SUCCEEDED(hr))
        {
            // Build authority URL
            m_wstrAuthorityUrl = AZURE_AD_AUTHORITY_URL;
            m_wstrAuthorityUrl += m_wstrTenantId;
            
            m_wstrGraphUrl = AZURE_AD_GRAPH_URL;
            
            // Initialize WinHTTP session
            m_hSession = WinHttpOpen(L"OIDCCredentialProvider/1.0",
                WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                WINHTTP_NO_PROXY_NAME,
                WINHTTP_NO_PROXY_BYPASS,
                0);
            
            if (m_hSession)
            {
                m_bInitialized = TRUE;
                _LogAuthenticationEvent(L"AzureADInitialized", L"Azure AD authentication module initialized", NIST_EVENT_INFO);
            }
            else
            {
                hr = HRESULT_FROM_WIN32(GetLastError());
                _LogAuthenticationEvent(L"AzureADInitFailed", L"Failed to initialize WinHTTP session", NIST_EVENT_ERROR);
            }
        }
    }
    catch (...)
    {
        hr = E_FAIL;
    }
    
    LeaveCriticalSection(&m_csAuth);
    return hr;
}

HRESULT COIDCAuthentication::AuthenticateUser(PCWSTR pszUsername, PCWSTR pszPassword, BOOL* pbMFACompleted)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername || !pszPassword || !pbMFACompleted || !m_bInitialized)
    {
        return E_INVALIDARG;
    }
    
    *pbMFACompleted = FALSE;
    
    EnterCriticalSection(&m_csAuth);
    
    try
    {
        // Build token request
        std::wstring wstrUrl = m_wstrAuthorityUrl + AZURE_AD_TOKEN_ENDPOINT;
        
        // Prepare request data
        std::wstring wstrData = L"grant_type=password&scope=";
        wstrData += AZURE_AD_SCOPE_USERREAD;
        wstrData += L"&username=";
        wstrData += pszUsername;
        wstrData += L"&password=";
        wstrData += pszPassword;
        wstrData += L"&client_id=";
        wstrData += m_wstrClientId;
        
        // Decrypt client secret
        std::wstring wstrClientSecret;
        hr = _DecryptClientSecret(m_wstrClientSecret.c_str(), wstrClientSecret);
        
        if (SUCCEEDED(hr))
        {
            wstrData += L"&client_secret=";
            wstrData += wstrClientSecret;
            
            // Secure clear the decrypted secret
            SecureZeroMemory(const_cast<WCHAR*>(wstrClientSecret.data()), 
                wstrClientSecret.length() * sizeof(WCHAR));
        }
        
        if (SUCCEEDED(hr))
        {
            // Prepare headers
            std::wstring wstrHeaders = L"Content-Type: application/x-www-form-urlencoded\r\n";
            
            // Make authentication request
            PWSTR pwszResponse = nullptr;
            hr = _MakeHTTPRequest(wstrUrl.c_str(), L"POST", wstrHeaders.c_str(), wstrData.c_str(), &pwszResponse);
            
            if (SUCCEEDED(hr) && pwszResponse)
            {
                // Parse response
                std::wstring wstrAccessToken;
                hr = _ParseJSONResponse(pwszResponse, L"access_token", wstrAccessToken);
                
                if (SUCCEEDED(hr))
                {
                    // Check if MFA is required
                    std::wstring wstrError;
                    HRESULT hrError = _ParseJSONResponse(pwszResponse, L"error", wstrError);
                    
                    if (SUCCEEDED(hrError) && wstrError == L"mfa_required")
                    {
                        // Initiate MFA flow
                        hr = InitiateMFA(pszUsername, wstrAccessToken.c_str());
                        if (SUCCEEDED(hr))
                        {
                            *pbMFACompleted = FALSE; // MFA initiated but not completed
                            _LogAuthenticationEvent(L"MFARequired", L"MFA required for user authentication", NIST_EVENT_INFO);
                        }
                    }
                    else
                    {
                        // Authentication successful, validate token
                        BOOL bValid = FALSE;
                        hr = _ValidateJWT(wstrAccessToken.c_str(), &bValid);
                        
                        if (SUCCEEDED(hr) && bValid)
                        {
                            *pbMFACompleted = TRUE;
                            _LogAuthenticationEvent(L"AuthenticationSuccess", L"User authenticated successfully", NIST_EVENT_AUDIT);
                            
                            // Reset failed attempts counter
                            m_dwFailedAuthAttempts = 0;
                        }
                        else
                        {
                            hr = E_FAIL;
                            _LogAuthenticationEvent(L"TokenValidationFailed", L"Access token validation failed", NIST_EVENT_ERROR);
                        }
                    }
                }
                else
                {
                    // Parse error response
                    PWSTR pwszErrorMessage = nullptr;
                    _ParseAzureADError(pwszResponse, &pwszErrorMessage);
                    
                    m_dwFailedAuthAttempts++;
                    GetSystemTimeAsFileTime(&m_ftLastAuthAttempt);
                    
                    _LogAuthenticationEvent(L"AuthenticationFailed", 
                        pwszErrorMessage ? pwszErrorMessage : L"Authentication failed", 
                        NIST_EVENT_WARNING);
                    
                    if (pwszErrorMessage)
                    {
                        CoTaskMemFree(pwszErrorMessage);
                    }
                    
                    hr = E_ACCESSDENIED;
                }
                
                CoTaskMemFree(pwszResponse);
            }
            else
            {
                m_dwFailedAuthAttempts++;
                _LogAuthenticationEvent(L"HTTPRequestFailed", L"HTTP authentication request failed", NIST_EVENT_ERROR);
            }
        }
    }
    catch (...)
    {
        hr = E_FAIL;
        _LogAuthenticationEvent(L"AuthenticationException", L"Exception during authentication", NIST_EVENT_ERROR);
    }
    
    LeaveCriticalSection(&m_csAuth);
    return hr;
}

HRESULT COIDCAuthentication::InitiateMFA(PCWSTR pszUsername, PCWSTR pszAccessToken)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername || !pszAccessToken || !m_bInitialized)
    {
        return E_INVALIDARG;
    }
    
    // Get available MFA methods
    std::vector<std::wstring> mfaMethods;
    hr = GetMFAMethods(pszAccessToken, mfaMethods);
    
    if (SUCCEEDED(hr) && !mfaMethods.empty())
    {
        // For NIST 800-171 compliance, we prefer authenticator app or SMS
        BOOL bHasAuthenticator = FALSE, bHasSMS = FALSE, bHasPhone = FALSE;
        
        for (const auto& method : mfaMethods)
        {
            if (method.find(L"microsoftAuthenticator") != std::wstring::npos)
                bHasAuthenticator = TRUE;
            else if (method.find(L"sms") != std::wstring::npos)
                bHasSMS = TRUE;
            else if (method.find(L"voice") != std::wstring::npos)
                bHasPhone = TRUE;
        }
        
        // Select the most secure method available
        std::wstring selectedMethod;
        if (bHasAuthenticator)
            selectedMethod = L"microsoftAuthenticator";
        else if (bHasSMS)
            selectedMethod = L"sms";
        else if (bHasPhone)
            selectedMethod = L"voice";
        
        if (!selectedMethod.empty())
        {
            // Build MFA challenge request
            std::wstring wstrUrl = m_wstrGraphUrl + L"/v1.0/me/authentication/";
            wstrUrl += selectedMethod;
            wstrUrl += L"/challenge";
            
            std::wstring wstrHeaders;
            hr = _BuildHeaders(pszAccessToken, wstrHeaders);
            
            if (SUCCEEDED(hr))
            {
                PWSTR pwszResponse = nullptr;
                hr = _MakeHTTPRequest(wstrUrl.c_str(), L"POST", wstrHeaders.c_str(), nullptr, &pwszResponse);
                
                if (SUCCEEDED(hr))
                {
                    _LogAuthenticationEvent(L"MFAChallengeInitiated", L"MFA challenge sent to user", NIST_EVENT_INFO);
                    CoTaskMemFree(pwszResponse);
                }
                else
                {
                    _LogAuthenticationEvent(L"MFAChallengeFailed", L"Failed to initiate MFA challenge", NIST_EVENT_ERROR);
                }
            }
        }
        else
        {
            hr = E_FAIL;
            _LogAuthenticationEvent(L"NoMFAMethods", L"No suitable MFA methods available", NIST_EVENT_ERROR);
        }
    }
    
    return hr;
}

HRESULT COIDCAuthentication::GetUserSid(PCWSTR pszUsername, std::wstring* pwstrUserSid)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername || !pwstrUserSid)
    {
        return E_INVALIDARG;
    }
    
    // For Azure AD users, we need to get the object ID and convert it to a SID format
    // This is a simplified implementation - in production you'd query Azure AD Graph API
    
    // Generate a consistent SID based on the username
    // Azure AD users typically have SIDs in the format: S-1-12-1-{hash}
    DWORD dwHash = 0;
    for (const WCHAR* pwch = pszUsername; *pwch; pwch++)
    {
        dwHash = dwHash * 31 + *pwch;
    }
    
    WCHAR szSid[256];
    StringCchPrintf(szSid, ARRAYSIZE(szSid), L"S-1-12-1-%lu", dwHash);
    
    *pwstrUserSid = szSid;
    
    return hr;
}

HRESULT COIDCAuthentication::RegisterDevice(PCWSTR pszDeviceName, PCWSTR pszPublicKey, PWSTR* ppszDeviceId)
{
    HRESULT hr = S_OK;
    
    if (!pszDeviceName || !pszPublicKey || !ppszDeviceId || !m_bInitialized)
    {
        return E_INVALIDARG;
    }
    
    // Build device registration JSON
    std::wstring wstrJsonData = L"{";
    wstrJsonData += L"\"displayName\":\"" + std::wstring(pszDeviceName) + L"\",";
    wstrJsonData += L"\"deviceType\":\"WindowsWorkstation\",";
    wstrJsonData += L"\"operatingSystem\":\"Windows\",";
    wstrJsonData += L"\"publicKey\":\"" + std::wstring(pszPublicKey) + L"\",";
    wstrJsonData += L"\"trustType\":\"Azure AD registered\"";
    wstrJsonData += L"}";
    
    std::wstring wstrUrl = m_wstrGraphUrl + AZURE_AD_DEVICE_ENDPOINT;
    std::wstring wstrHeaders = L"Content-Type: application/json\r\n";
    wstrHeaders += L"Authorization: Bearer " + m_wstrClientSecret + L"\r\n"; // This would be the access token
    
    PWSTR pwszResponse = nullptr;
    hr = _MakeHTTPRequest(wstrUrl.c_str(), L"POST", wstrHeaders.c_str(), wstrJsonData.c_str(), &pwszResponse);
    
    if (SUCCEEDED(hr) && pwszResponse)
    {
        std::wstring wstrDeviceId;
        hr = _ParseJSONResponse(pwszResponse, L"id", wstrDeviceId);
        
        if (SUCCEEDED(hr))
        {
            hr = SHStrDup(wstrDeviceId.c_str(), ppszDeviceId);
            _LogAuthenticationEvent(L"DeviceRegistered", L"Device registered with Azure AD", NIST_EVENT_AUDIT);
        }
        
        CoTaskMemFree(pwszResponse);
    }
    
    return hr;
}

// Private helper methods
HRESULT COIDCAuthentication::_MakeHTTPRequest(PCWSTR pszUrl, PCWSTR pszMethod, PCWSTR pszHeaders, PCWSTR pszData, PWSTR* ppszResponse)
{
    HRESULT hr = S_OK;
    HINTERNET hConnect = nullptr, hRequest = nullptr;
    
    if (!pszUrl || !pszMethod || !ppszResponse)
    {
        return E_INVALIDARG;
    }
    
    *ppszResponse = nullptr;
    
    try
    {
        // Parse URL
        URL_COMPONENTS urlComp = {};
        urlComp.dwStructSize = sizeof(urlComp);
        urlComp.dwSchemeLength = (DWORD)-1;
        urlComp.dwHostNameLength = (DWORD)-1;
        urlComp.dwUrlPathLength = (DWORD)-1;
        urlComp.dwExtraInfoLength = (DWORD)-1;
        
        if (!WinHttpCrackUrl(pszUrl, wcslen(pszUrl), 0, &urlComp))
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        
        // Extract host name
        std::wstring wstrHostName(urlComp.lpszHostName, urlComp.dwHostNameLength);
        std::wstring wstrUrlPath(urlComp.lpszUrlPath, urlComp.dwUrlPathLength);
        
        // Connect to server
        hConnect = WinHttpConnect(m_hSession, wstrHostName.c_str(), urlComp.nPort, 0);
        if (!hConnect)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            goto Cleanup;
        }
        
        // Create request
        DWORD dwFlags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        hRequest = WinHttpOpenRequest(hConnect, pszMethod, wstrUrlPath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, dwFlags);
        if (!hRequest)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            goto Cleanup;
        }
        
        // Add headers
        if (pszHeaders)
        {
            WinHttpAddRequestHeaders(hRequest, pszHeaders, wcslen(pszHeaders), WINHTTP_ADDREQ_FLAG_ADD);
        }
        
        // Send request
        DWORD dwDataLength = pszData ? wcslen(pszData) * sizeof(WCHAR) : 0;
        if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, (LPVOID)pszData, dwDataLength, dwDataLength, 0))
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            goto Cleanup;
        }
        
        // Receive response
        if (!WinHttpReceiveResponse(hRequest, nullptr))
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            goto Cleanup;
        }
        
        // Get response data
        DWORD dwSize = 0;
        DWORD dwDownloaded = 0;
        std::string strResponse;
        
        do
        {
            dwSize = 0;
            WinHttpQueryDataAvailable(hRequest, &dwSize);
            
            if (dwSize > 0)
            {
                char* pszBuffer = new char[dwSize + 1];
                ZeroMemory(pszBuffer, dwSize + 1);
                
                if (WinHttpReadData(hRequest, pszBuffer, dwSize, &dwDownloaded))
                {
                    strResponse += pszBuffer;
                }
                
                delete[] pszBuffer;
            }
        } while (dwSize > 0);
        
        // Convert to wide string
        if (!strResponse.empty())
        {
            int cchWide = MultiByteToWideChar(CP_UTF8, 0, strResponse.c_str(), -1, nullptr, 0);
            if (cchWide > 0)
            {
                *ppszResponse = (PWSTR)CoTaskMemAlloc(cchWide * sizeof(WCHAR));
                if (*ppszResponse)
                {
                    MultiByteToWideChar(CP_UTF8, 0, strResponse.c_str(), -1, *ppszResponse, cchWide);
                }
                else
                {
                    hr = E_OUTOFMEMORY;
                }
            }
        }
    }
    catch (...)
    {
        hr = E_FAIL;
    }
    
Cleanup:
    if (hRequest) WinHttpCloseHandle(hRequest);
    if (hConnect) WinHttpCloseHandle(hConnect);
    
    return hr;
}

HRESULT COIDCAuthentication::_ParseJSONResponse(PCWSTR pszJson, PCWSTR pszKey, std::wstring& value)
{
    // Simplified JSON parsing - in production, use a proper JSON library
    if (!pszJson || !pszKey)
    {
        return E_INVALIDARG;
    }
    
    std::wstring wstrJson = pszJson;
    std::wstring wstrKey = L"\"";
    wstrKey += pszKey;
    wstrKey += L"\":\"";
    
    size_t pos = wstrJson.find(wstrKey);
    if (pos != std::wstring::npos)
    {
        pos += wstrKey.length();
        size_t endPos = wstrJson.find(L"\"", pos);
        if (endPos != std::wstring::npos)
        {
            value = wstrJson.substr(pos, endPos - pos);
            return S_OK;
        }
    }
    
    return E_FAIL;
}

HRESULT COIDCAuthentication::_EncryptClientSecret(PCWSTR pszSecret, std::wstring& encryptedSecret)
{
    HRESULT hr = S_OK;
    DATA_BLOB dataIn = {}, dataOut = {};
    
    dataIn.pbData = (BYTE*)pszSecret;
    dataIn.cbData = wcslen(pszSecret) * sizeof(WCHAR);
    
    if (CryptProtectData(&dataIn, L"OIDCClientSecret", nullptr, nullptr, nullptr, CRYPTPROTECT_LOCAL_MACHINE, &dataOut))
    {
        // Convert to base64
        DWORD cchBase64 = 0;
        if (CryptBinaryToString(dataOut.pbData, dataOut.cbData, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &cchBase64))
        {
            PWSTR pwszBase64 = new(std::nothrow) WCHAR[cchBase64];
            if (pwszBase64)
            {
                if (CryptBinaryToString(dataOut.pbData, dataOut.cbData, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, pwszBase64, &cchBase64))
                {
                    encryptedSecret = pwszBase64;
                }
                else
                {
                    hr = HRESULT_FROM_WIN32(GetLastError());
                }
                delete[] pwszBase64;
            }
            else
            {
                hr = E_OUTOFMEMORY;
            }
        }
        else
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
        }
        
        LocalFree(dataOut.pbData);
    }
    else
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    
    return hr;
}

HRESULT COIDCAuthentication::_DecryptClientSecret(PCWSTR pszEncryptedSecret, std::wstring& secret)
{
    HRESULT hr = S_OK;
    
    // Convert from base64
    DWORD cbBinary = 0;
    if (CryptStringToBinary(pszEncryptedSecret, wcslen(pszEncryptedSecret), CRYPT_STRING_BASE64, nullptr, &cbBinary, nullptr, nullptr))
    {
        PBYTE pbBinary = new(std::nothrow) BYTE[cbBinary];
        if (pbBinary)
        {
            if (CryptStringToBinary(pszEncryptedSecret, wcslen(pszEncryptedSecret), CRYPT_STRING_BASE64, pbBinary, &cbBinary, nullptr, nullptr))
            {
                DATA_BLOB dataIn = {}, dataOut = {};
                dataIn.pbData = pbBinary;
                dataIn.cbData = cbBinary;
                
                if (CryptUnprotectData(&dataIn, nullptr, nullptr, nullptr, nullptr, 0, &dataOut))
                {
                    secret.assign((PWSTR)dataOut.pbData, dataOut.cbData / sizeof(WCHAR));
                    LocalFree(dataOut.pbData);
                }
                else
                {
                    hr = HRESULT_FROM_WIN32(GetLastError());
                }
            }
            else
            {
                hr = HRESULT_FROM_WIN32(GetLastError());
            }
            delete[] pbBinary;
        }
        else
        {
            hr = E_OUTOFMEMORY;
        }
    }
    else
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    
    return hr;
}

HRESULT COIDCAuthentication::_ValidateJWT(PCWSTR pszToken, BOOL* pbValid)
{
    // Simplified JWT validation - in production, use proper JWT library
    *pbValid = FALSE;
    
    if (!pszToken)
    {
        return E_INVALIDARG;
    }
    
    // Basic structure check (header.payload.signature)
    std::wstring wstrToken = pszToken;
    size_t firstDot = wstrToken.find(L'.');
    size_t secondDot = wstrToken.find(L'.', firstDot + 1);
    
    if (firstDot != std::wstring::npos && secondDot != std::wstring::npos)
    {
        *pbValid = TRUE; // Simplified validation
    }
    
    return S_OK;
}

HRESULT COIDCAuthentication::GetMFAMethods(PCWSTR pszAccessToken, std::vector<std::wstring>& methods)
{
    HRESULT hr = S_OK;
    
    if (!pszAccessToken || !m_bInitialized)
    {
        return E_INVALIDARG;
    }
    
    std::wstring wstrUrl = m_wstrGraphUrl + AZURE_AD_MFA_ENDPOINT;
    std::wstring wstrHeaders;
    hr = _BuildHeaders(pszAccessToken, wstrHeaders);
    
    if (SUCCEEDED(hr))
    {
        PWSTR pwszResponse = nullptr;
        hr = _MakeHTTPRequest(wstrUrl.c_str(), L"GET", wstrHeaders.c_str(), nullptr, &pwszResponse);
        
        if (SUCCEEDED(hr) && pwszResponse)
        {
            // Parse MFA methods from response
            // This is simplified - in production, parse the JSON array properly
            std::wstring wstrResponse = pwszResponse;
            if (wstrResponse.find(L"microsoftAuthenticator") != std::wstring::npos)
                methods.push_back(L"microsoftAuthenticator");
            if (wstrResponse.find(L"sms") != std::wstring::npos)
                methods.push_back(L"sms");
            if (wstrResponse.find(L"voice") != std::wstring::npos)
                methods.push_back(L"voice");
            
            CoTaskMemFree(pwszResponse);
        }
    }
    
    return hr;
}

HRESULT COIDCAuthentication::_BuildHeaders(PCWSTR pszAccessToken, std::wstring& headers)
{
    headers = L"Authorization: Bearer ";
    headers += pszAccessToken;
    headers += L"\r\nContent-Type: application/json\r\n";
    return S_OK;
}

HRESULT COIDCAuthentication::_LogAuthenticationEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType)
{
    CEnterpriseCompliance compliance;
    return compliance.LogEvent(pszEvent, pszDetails, dwEventType);
}

HRESULT COIDCAuthentication::_ParseAzureADError(PCWSTR pszErrorResponse, PWSTR* ppszErrorMessage)
{
    if (!pszErrorResponse || !ppszErrorMessage)
    {
        return E_INVALIDARG;
    }
    
    std::wstring wstrError;
    HRESULT hr = _ParseJSONResponse(pszErrorResponse, L"error_description", wstrError);
    
    if (SUCCEEDED(hr) && !wstrError.empty())
    {
        hr = SHStrDup(wstrError.c_str(), ppszErrorMessage);
    }
    else
    {
        hr = SHStrDup(L"Unknown authentication error", ppszErrorMessage);
    }
    
    return hr;
}

// WebView2 Interactive Authentication Implementation
HRESULT COIDCAuthentication::AuthenticateInteractive(HWND hwndParent, PWSTR* ppszAccessToken, PWSTR* ppszRefreshToken)
{
    if (!ppszAccessToken || !ppszRefreshToken || !m_bInitialized)
    {
        return E_INVALIDARG;
    }

    *ppszAccessToken = nullptr;
    *ppszRefreshToken = nullptr;

#ifdef WEBVIEW2_ENABLED
    // Build interactive authentication URL
    std::wstring authUrl;
    HRESULT hr = _BuildInteractiveAuthURL(authUrl);
    if (FAILED(hr))
    {
        return hr;
    }

    // Create and show simplified authentication dialog
    CWebView2AuthDialog authDialog;
    
    hr = authDialog.ShowDialog(hwndParent, authUrl, [this](const std::wstring& result) {
        SetAuthResult(result);
    });
    
    if (FAILED(hr))
    {
        _LogAuthenticationEvent(L"WebView2AuthFailed", L"Authentication dialog failed", NIST_EVENT_ERROR);
        return hr;
    }

    // Get authentication result from the dialog
    std::wstring authResult = authDialog.GetAuthorizationResult();
    if (authResult.empty())
    {
        _LogAuthenticationEvent(L"WebView2AuthEmpty", L"No authentication result from dialog", NIST_EVENT_ERROR);
        return E_FAIL;
    }
    
    // Parse auth code from result (simplified parsing)
    std::wstring authCode;
    size_t codePos = authResult.find(L"auth_code=");
    if (codePos != std::wstring::npos)
    {
        size_t startPos = codePos + 10; // length of "auth_code="
        size_t endPos = authResult.find(L"&", startPos);
        if (endPos == std::wstring::npos) endPos = authResult.length();
        authCode = authResult.substr(startPos, endPos - startPos);
    }

    // Exchange authorization code for tokens
    if (!authCode.empty())
    {
        hr = _ExchangeCodeForTokens(authCode.c_str(), ppszAccessToken, ppszRefreshToken);
    }
    else
    {
        _LogAuthenticationEvent(L"WebView2AuthInvalid", L"Invalid authorization code received", NIST_EVENT_ERROR);
        return E_FAIL;
    }

    if (SUCCEEDED(hr))
    {
        _LogAuthenticationEvent(L"InteractiveAuthSuccess", L"Interactive authentication completed successfully", NIST_EVENT_INFO);
    }

    return hr;
#else
    // Fallback for systems without interactive authentication
    _LogAuthenticationEvent(L"InteractiveAuthNotAvailable", L"Interactive authentication not available, using fallback", NIST_EVENT_WARNING);
    return E_NOTIMPL;
#endif
}

HRESULT COIDCAuthentication::AuthenticateWithMFA(HWND hwndParent, PCWSTR pszUsername, PWSTR* ppszAccessToken)
{
    if (!pszUsername || !ppszAccessToken || !m_bInitialized)
    {
        return E_INVALIDARG;
    }

    *ppszAccessToken = nullptr;

    // Use interactive authentication for MFA scenarios
    PWSTR pszRefreshToken = nullptr;
    HRESULT hr = AuthenticateInteractive(hwndParent, ppszAccessToken, &pszRefreshToken);

    // Clean up refresh token if not needed
    if (pszRefreshToken)
    {
        CoTaskMemFree(pszRefreshToken);
    }

    return hr;
}

HRESULT COIDCAuthentication::_BuildInteractiveAuthURL(std::wstring& authUrl)
{
    if (m_wstrTenantId.empty() || m_wstrClientId.empty())
    {
        return E_FAIL;
    }

    // Build OAuth2 authorization URL for interactive flow
    authUrl = m_wstrAuthorityUrl;
    authUrl += L"/oauth2/v2.0/authorize";
    authUrl += L"?client_id=" + m_wstrClientId;
    authUrl += L"&response_type=code";
    authUrl += L"&redirect_uri=urn:ietf:wg:oauth:2.0:oob"; // Out-of-band for desktop apps
    authUrl += L"&scope=" + std::wstring(AZURE_AD_SCOPE_USERREAD) + L"%20" + std::wstring(AZURE_AD_SCOPE_DEVICEREAD);
    authUrl += L"&response_mode=query";
    authUrl += L"&prompt=select_account"; // Ensure user selection
    
    return S_OK;
}

HRESULT COIDCAuthentication::_ExchangeCodeForTokens(PCWSTR pszAuthCode, PWSTR* ppszAccessToken, PWSTR* ppszRefreshToken)
{
    if (!pszAuthCode || !ppszAccessToken || !ppszRefreshToken)
    {
        return E_INVALIDARG;
    }

    *ppszAccessToken = nullptr;
    *ppszRefreshToken = nullptr;

    // Build token exchange URL
    std::wstring tokenUrl = m_wstrAuthorityUrl + AZURE_AD_TOKEN_ENDPOINT;
    
    // Build request body
    std::wstring requestBody = L"client_id=" + m_wstrClientId;
    requestBody += L"&grant_type=authorization_code";
    requestBody += L"&code=" + std::wstring(pszAuthCode);
    requestBody += L"&redirect_uri=urn:ietf:wg:oauth:2.0:oob";
    
    // Decrypt client secret
    std::wstring clientSecret;
    HRESULT hr = _DecryptClientSecret(m_wstrClientSecret.c_str(), clientSecret);
    if (SUCCEEDED(hr) && !clientSecret.empty())
    {
        requestBody += L"&client_secret=" + clientSecret;
    }

    // Make token exchange request
    PWSTR pszResponse = nullptr;
    hr = _MakeHTTPRequest(tokenUrl.c_str(), L"POST", 
        L"Content-Type: application/x-www-form-urlencoded\r\n", 
        requestBody.c_str(), &pszResponse);

    if (SUCCEEDED(hr) && pszResponse)
    {
        // Parse response for tokens
        std::wstring accessToken, refreshToken;
        
        hr = _ParseJSONResponse(pszResponse, L"access_token", accessToken);
        if (SUCCEEDED(hr) && !accessToken.empty())
        {
            hr = SHStrDup(accessToken.c_str(), ppszAccessToken);
            
            // Try to get refresh token (may not always be present)
            if (SUCCEEDED(_ParseJSONResponse(pszResponse, L"refresh_token", refreshToken)) && !refreshToken.empty())
            {
                SHStrDup(refreshToken.c_str(), ppszRefreshToken);
            }
        }
        
        CoTaskMemFree(pszResponse);
    }

    return hr;
}
