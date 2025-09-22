#include "pch.h"
#include "OIDCCredential.h"
#include "helpers.h"
#include "OIDCCredentialProvider.h"
#include "OIDCAuthentication.h"
#include "WHFBManager.h"
#include "EnterpriseCompliance.h"
#include "EventLogging.h"
#include "resource.h"

#define SECURITY_WIN32
#include <strsafe.h>
#include <sddl.h>
#include <ntsecapi.h>
#include <security.h>
#include <shellapi.h>

// Define timeout error constant if not available
#ifndef E_TIMEOUT
#define E_TIMEOUT HRESULT_FROM_WIN32(ERROR_TIMEOUT)
#endif

COIDCCredential::COIDCCredential() :
    m_cRef(1),
    m_cpus(CPUS_INVALID),
    m_rgFieldDescriptors(nullptr),
    m_cFieldDescriptors(0),
    m_pProvider(nullptr),
    m_pCredProvCredentialEvents(nullptr),
    m_hUserToken(nullptr),
    m_dwFailedAttempts(0),
    m_bMFACompleted(FALSE),
    m_bWHFBEnrollmentStarted(FALSE),
    m_authCancelled(FALSE),
    m_serverSocket(INVALID_SOCKET),
    m_serverRunning(FALSE)
{
    DllAddRef();
    
    // Initialize field strings
    ZeroMemory(m_rgFieldStrings, sizeof(m_rgFieldStrings));
    
    // Initialize critical section
    InitializeCriticalSection(&m_csCredential);
    
    // Get current time for security tracking
    GetSystemTimeAsFileTime(&m_ftLastAttempt);
}

COIDCCredential::~COIDCCredential()
{
    // Stop HTTP server if running
    if (m_serverRunning) {
        _StopCallbackServer();
    }
    
    // Secure cleanup
    _SecureZeroPassword();
    _ClearFields();
    
    if (m_rgFieldDescriptors)
    {
        CoTaskMemFree(m_rgFieldDescriptors);
    }
    
    if (m_pCredProvCredentialEvents)
    {
        m_pCredProvCredentialEvents->Release();
    }
    
    if (m_hUserToken)
    {
        CloseHandle(m_hUserToken);
    }
    
    DeleteCriticalSection(&m_csCredential);
    
    DllRelease();
}

// IUnknown
STDMETHODIMP_(ULONG) COIDCCredential::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) COIDCCredential::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (!cRef)
    {
        delete this;
    }
    return cRef;
}

STDMETHODIMP COIDCCredential::QueryInterface(REFIID riid, void** ppv)
{
    static const QITAB qit[] =
    {
        QITABENT(COIDCCredential, ICredentialProviderCredential),
        QITABENT(COIDCCredential, ICredentialProviderCredential2),
        {0},
    };
    return QISearch(this, qit, riid, ppv);
}

// Initialization
HRESULT COIDCCredential::Initialize(
    CREDENTIAL_PROVIDER_USAGE_SCENARIO cpus,
    const CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* rgcpfd,
    DWORD cCpfd,
    COIDCCredentialProvider* pProvider)
{
    HRESULT hr = S_OK;
    
    m_cpus = cpus;
    m_pProvider = pProvider;
    
    // Copy field descriptors
    m_cFieldDescriptors = cCpfd;
    m_rgFieldDescriptors = static_cast<CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR*>(
        CoTaskMemAlloc(sizeof(CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR) * cCpfd));
    
    if (m_rgFieldDescriptors)
    {
        CopyMemory(m_rgFieldDescriptors, rgcpfd, 
            sizeof(CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR) * cCpfd);
        
        // Initialize field strings with default values for user-specific tiles
        hr = _SetFieldString(OIDCFI_LABEL, L"OIDC Login");
        if (SUCCEEDED(hr))
        {
            // Leave username empty for user input
            hr = _SetFieldString(OIDCFI_USERNAME, L"");
        }
        if (SUCCEEDED(hr))
        {
            hr = _SetFieldString(OIDCFI_PASSWORD, L"");
        }
    }
    else
    {
        hr = E_OUTOFMEMORY;
    }
    
    return hr;
}

// ICredentialProviderCredential
STDMETHODIMP COIDCCredential::Advise(ICredentialProviderCredentialEvents* pcpce)
{
    if (m_pCredProvCredentialEvents != nullptr)
    {
        m_pCredProvCredentialEvents->Release();
    }
    
    m_pCredProvCredentialEvents = pcpce;
    if (m_pCredProvCredentialEvents != nullptr)
    {
        m_pCredProvCredentialEvents->AddRef();
    }
    
    return S_OK;
}

STDMETHODIMP COIDCCredential::UnAdvise()
{
    if (m_pCredProvCredentialEvents)
    {
        m_pCredProvCredentialEvents->Release();
        m_pCredProvCredentialEvents = nullptr;
    }
    
    return S_OK;
}

STDMETHODIMP COIDCCredential::SetSelected(BOOL* pbAutoLogon)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"OIDCCredential::SetSelected called");
    
    *pbAutoLogon = FALSE;
    
    // Log selection event for NIST compliance
    _LogSecurityEvent(L"CredentialSelected", L"OIDC credential selected", NIST_EVENT_AUDIT);
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"OIDCCredential::SetSelected completed - AutoLogon=FALSE");
    return S_OK;
}

STDMETHODIMP COIDCCredential::SetDeselected()
{
    // Clear sensitive data when deselected
    _SecureZeroPassword();
    
    return S_OK;
}

STDMETHODIMP COIDCCredential::GetFieldState(
    DWORD dwFieldID,
    CREDENTIAL_PROVIDER_FIELD_STATE* pcpfs,
    CREDENTIAL_PROVIDER_FIELD_INTERACTIVE_STATE* pcpfis)
{
    HRESULT hr = E_INVALIDARG;
    
    if (dwFieldID < m_cFieldDescriptors && pcpfs && pcpfis)
    {
        *pcpfis = CPFIS_NONE;
        
        switch (dwFieldID)
        {
        case OIDCFI_TILEIMAGE:
            *pcpfs = CPFS_DISPLAY_IN_BOTH;
            break;
        case OIDCFI_LABEL:
            *pcpfs = CPFS_DISPLAY_IN_BOTH;
            break;
        case OIDCFI_USERNAME:
            // Show username field as editable input
            *pcpfs = CPFS_DISPLAY_IN_BOTH;
            *pcpfis = CPFIS_FOCUSED;
            break;
        case OIDCFI_PASSWORD:
            // Hide password field initially - not needed for OIDC
            *pcpfs = CPFS_HIDDEN;
            break;
        case OIDCFI_SUBMIT:
            *pcpfs = CPFS_DISPLAY_IN_BOTH;
            break;
        case OIDCFI_FORGOT_PASSWORD:
            *pcpfs = CPFS_DISPLAY_IN_BOTH;
            break;
        default:
            hr = E_INVALIDARG;
            break;
        }
        
        if (dwFieldID < OIDCFI_NUM_FIELDS)
        {
            hr = S_OK;
        }
    }
    
    return hr;
}

STDMETHODIMP COIDCCredential::GetStringValue(DWORD dwFieldID, PWSTR* ppwsz)
{
    return _GetFieldString(dwFieldID, ppwsz);
}

STDMETHODIMP COIDCCredential::GetBitmapValue(DWORD dwFieldID, HBITMAP* phbmp)
{
    HRESULT hr = E_INVALIDARG;
    
    if (dwFieldID == OIDCFI_TILEIMAGE && phbmp)
    {
        HBITMAP hbmp = nullptr;
        
        // Try to load custom icon from registry configuration
        if (m_pProvider)
        {
            std::wstring iconPath = m_pProvider->GetIconPath();
            if (!iconPath.empty())
            {
                // Load custom icon from file
                hbmp = (HBITMAP)LoadImage(nullptr, iconPath.c_str(), IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE);
                if (hbmp == nullptr)
                {
                    // Try loading as icon and convert to bitmap
                    HICON hIcon = (HICON)LoadImage(nullptr, iconPath.c_str(), IMAGE_ICON, 32, 32, LR_LOADFROMFILE);
                    if (hIcon)
                    {
                        // Convert icon to bitmap
                        HDC hdc = GetDC(nullptr);
                        HDC hdcMem = CreateCompatibleDC(hdc);
                        hbmp = CreateCompatibleBitmap(hdc, 32, 32);
                        HBITMAP hbmpOld = (HBITMAP)SelectObject(hdcMem, hbmp);
                        
                        DrawIconEx(hdcMem, 0, 0, hIcon, 32, 32, 0, nullptr, DI_NORMAL);
                        
                        SelectObject(hdcMem, hbmpOld);
                        DeleteDC(hdcMem);
                        ReleaseDC(nullptr, hdc);
                        DestroyIcon(hIcon);
                    }
                }
            }
        }
        
        // Fall back to default tile image if custom icon loading failed
        if (hbmp == nullptr)
        {
            hbmp = LoadBitmap(GetModuleHandle(nullptr), MAKEINTRESOURCE(IDB_TILE_IMAGE));
        }
        
        if (hbmp != nullptr)
        {
            hr = S_OK;
            *phbmp = hbmp;
        }
        else
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
        }
    }
    
    return hr;
}

STDMETHODIMP COIDCCredential::GetCheckboxValue(DWORD dwFieldID, BOOL* pbChecked, PWSTR* ppwszLabel)
{
    UNREFERENCED_PARAMETER(dwFieldID);
    UNREFERENCED_PARAMETER(pbChecked);
    UNREFERENCED_PARAMETER(ppwszLabel);
    
    return E_NOTIMPL;
}

STDMETHODIMP COIDCCredential::GetComboBoxValueCount(DWORD dwFieldID, DWORD* pcItems, DWORD* pdwSelectedItem)
{
    UNREFERENCED_PARAMETER(dwFieldID);
    UNREFERENCED_PARAMETER(pcItems);
    UNREFERENCED_PARAMETER(pdwSelectedItem);
    
    return E_NOTIMPL;
}

STDMETHODIMP COIDCCredential::GetComboBoxValueAt(DWORD dwFieldID, DWORD dwItem, PWSTR* ppwsz)
{
    UNREFERENCED_PARAMETER(dwFieldID);
    UNREFERENCED_PARAMETER(dwItem);
    UNREFERENCED_PARAMETER(ppwsz);
    
    return E_NOTIMPL;
}

STDMETHODIMP COIDCCredential::GetSubmitButtonValue(DWORD dwFieldID, DWORD* pdwAdjacentTo)
{
    HRESULT hr = E_INVALIDARG;
    
    if (dwFieldID == OIDCFI_SUBMIT && pdwAdjacentTo)
    {
        *pdwAdjacentTo = OIDCFI_PASSWORD;
        hr = S_OK;
    }
    
    return hr;
}

STDMETHODIMP COIDCCredential::SetStringValue(DWORD dwFieldID, PCWSTR pwz)
{
    return _SetFieldString(dwFieldID, pwz);
}

STDMETHODIMP COIDCCredential::SetCheckboxValue(DWORD dwFieldID, BOOL bChecked)
{
    UNREFERENCED_PARAMETER(dwFieldID);
    UNREFERENCED_PARAMETER(bChecked);
    
    return E_NOTIMPL;
}

STDMETHODIMP COIDCCredential::SetComboBoxSelectedValue(DWORD dwFieldID, DWORD dwSelectedItem)
{
    UNREFERENCED_PARAMETER(dwFieldID);
    UNREFERENCED_PARAMETER(dwSelectedItem);
    
    return E_NOTIMPL;
}

STDMETHODIMP COIDCCredential::CommandLinkClicked(DWORD dwFieldID)
{
    WCHAR szLog[256];
    swprintf_s(szLog, L"OIDCCredential::CommandLinkClicked called with dwFieldID=%d", dwFieldID);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    HRESULT hr = S_OK;
    
    if (dwFieldID == OIDCFI_FORGOT_PASSWORD)
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"CommandLinkClicked: Forgot password link clicked");
        // Show help dialog or redirect to IT support
        MessageBox(nullptr, 
            L"Please contact the IT Service Desk for assistance with password reset.\n\n"
            L"For compliance, password resets must be performed through secure channels.",
            L"OIDC - Password Assistance", 
            MB_OK | MB_ICONINFORMATION);
            
        _LogSecurityEvent(L"ForgotPasswordClicked", L"User requested password assistance", NIST_EVENT_AUDIT);
    }
    else
    {
        swprintf_s(szLog, L"CommandLinkClicked: Unknown field ID %d clicked", dwFieldID);
        WriteEventLog(EVENTLOG_WARNING_TYPE, szLog);
    }
    
    return hr;
}

STDMETHODIMP COIDCCredential::GetSerialization(
    CREDENTIAL_PROVIDER_GET_SERIALIZATION_RESPONSE* pcpgsr,
    CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs,
    PWSTR* ppwszOptionalStatusText,
    CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"OIDCCredential::GetSerialization called - authentication flow starting");
    
    HRESULT hr = E_FAIL;
    PWSTR pwszUsername = nullptr;
    PWSTR pwszDomain = nullptr;
    
    EnterCriticalSection(&m_csCredential);
    
    // Get username from the field
    PWSTR pwszEnteredUsername = nullptr;
    hr = _GetFieldString(OIDCFI_USERNAME, &pwszEnteredUsername);
    
    if (FAILED(hr) || !pwszEnteredUsername || wcslen(pwszEnteredUsername) == 0)
    {
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"GetSerialization: No username entered or failed to get username");
        
        // No username entered
        *pcpgsr = CPGSR_NO_CREDENTIAL_NOT_FINISHED;
        
        if (ppwszOptionalStatusText)
        {
            SHStrDup(L"Please enter a username.", ppwszOptionalStatusText);
        }
        if (pcpsiOptionalStatusIcon)
        {
            *pcpsiOptionalStatusIcon = CPSI_ERROR;
        }
        
        hr = S_FALSE;
        goto Cleanup;
    }
    
    WCHAR szLog[512];
    swprintf_s(szLog, L"GetSerialization: Username entered: %s", pwszEnteredUsername);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    // Show status that authentication is starting
    *pcpgsr = CPGSR_NO_CREDENTIAL_NOT_FINISHED;
    
    if (ppwszOptionalStatusText)
    {
        SHStrDup(L"Starting OIDC authentication...", ppwszOptionalStatusText);
    }
    if (pcpsiOptionalStatusIcon)
    {
        *pcpsiOptionalStatusIcon = CPSI_NONE;
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetSerialization: Starting NIST compliance validation");
    
    // Validate NIST compliance first
    hr = _ValidateNISTCompliance();
    if (FAILED(hr))
    {
        WCHAR szErr[256];
        swprintf_s(szErr, L"GetSerialization: NIST compliance validation failed with HRESULT=0x%08X", hr);
        WriteEventLog(EVENTLOG_ERROR_TYPE, szErr);
        
        if (ppwszOptionalStatusText)
        {
            SHStrDup(L"System security validation failed. Contact IT support.", ppwszOptionalStatusText);
        }
        if (pcpsiOptionalStatusIcon)
        {
            *pcpsiOptionalStatusIcon = CPSI_ERROR;
        }
        hr = S_FALSE;
        goto Cleanup;
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetSerialization: NIST compliance validation passed, starting Azure AD authentication");
    
    // Authenticate with Azure AD/OIDC provider - this will launch the browser
    hr = _AuthenticateWithAzureAD();
    if (FAILED(hr))
    {
        WCHAR szErr[256];
        swprintf_s(szErr, L"GetSerialization: Azure AD authentication failed with HRESULT=0x%08X", hr);
        WriteEventLog(EVENTLOG_ERROR_TYPE, szErr);
        
        // Increment failed attempts counter
        m_dwFailedAttempts++;
        GetSystemTimeAsFileTime(&m_ftLastAttempt);
        
        _LogSecurityEvent(L"AuthenticationFailed", L"OIDC authentication failed", NIST_EVENT_WARNING);
        
        if (ppwszOptionalStatusText)
        {
            SHStrDup(L"Authentication failed. Please try again or contact IT support.", ppwszOptionalStatusText);
        }
        if (pcpsiOptionalStatusIcon)
        {
            *pcpsiOptionalStatusIcon = CPSI_ERROR;
        }
        
        hr = S_FALSE;
        goto Cleanup;
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetSerialization: Azure AD authentication succeeded, creating logon token");
    
    // Create logon token
    hr = _CreateLogonToken(&pwszUsername, &pwszDomain);
    
    if (SUCCEEDED(hr))
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetSerialization: Logon token created successfully");
        
        // For now, create a simple credential structure for testing
        // TODO: Implement proper hybrid OIDC authentication
        ZeroMemory(pcpcs, sizeof(*pcpcs));
        pcpcs->ulAuthenticationPackage = 0;
        pcpcs->cbSerialization = 0;
        pcpcs->rgbSerialization = nullptr;
        
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"GetSerialization: Using placeholder authentication - implement OIDC hybrid approach");
        hr = E_NOTIMPL; // Temporarily return not implemented to avoid Windows login issues
        
        if (SUCCEEDED(hr))
        {
            *pcpgsr = CPGSR_RETURN_CREDENTIAL_FINISHED;
            
            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetSerialization: Credential serialization complete, initiating WHFB enrollment");
            
            // Start WHFB enrollment process
            _InitiateWHFBEnrollment();
            
            _LogSecurityEvent(L"AuthenticationSuccessful", L"User authenticated successfully", NIST_EVENT_AUDIT);
            
            if (ppwszOptionalStatusText)
            {
                SHStrDup(L"Authentication successful. Setting up Windows Hello for Business...", ppwszOptionalStatusText);
            }
            if (pcpsiOptionalStatusIcon)
            {
                *pcpsiOptionalStatusIcon = CPSI_SUCCESS;
            }
        }
        else
        {
            WCHAR szErr[256];
            swprintf_s(szErr, L"GetSerialization: Failed to create credential serialization with HRESULT=0x%08X", hr);
            WriteEventLog(EVENTLOG_ERROR_TYPE, szErr);
        }
        
        CoTaskMemFree(pwszUsername);
        CoTaskMemFree(pwszDomain);
    }
    else
    {
        WCHAR szErr[256];
        swprintf_s(szErr, L"GetSerialization: Failed to create logon token with HRESULT=0x%08X", hr);
        WriteEventLog(EVENTLOG_ERROR_TYPE, szErr);
    }
    
Cleanup:
    if (pwszEnteredUsername)
    {
        CoTaskMemFree(pwszEnteredUsername);
    }
    
    WCHAR szResult[256];
    swprintf_s(szResult, L"GetSerialization: Exiting with HRESULT=0x%08X", hr);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szResult);
    
    LeaveCriticalSection(&m_csCredential);
    return hr;
}

STDMETHODIMP COIDCCredential::ReportResult(
    NTSTATUS ntsStatus,
    NTSTATUS ntsSubstatus,
    PWSTR* ppwszOptionalStatusText,
    CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon)
{
    WCHAR szLog[512];
    swprintf_s(szLog, L"OIDCCredential::ReportResult called with ntsStatus=0x%08X, ntsSubstatus=0x%08X", 
               ntsStatus, ntsSubstatus);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    UNREFERENCED_PARAMETER(ntsSubstatus);
    
    if (NT_SUCCESS(ntsStatus))
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"ReportResult: Successful logon - completing WHFB setup");
        
        // Successful logon - complete WHFB setup and disable password provider
        _InitiateWHFBEnrollment();
        _DisablePasswordProvider();
        
        _LogSecurityEvent(L"LogonCompleted", L"User logon completed successfully", NIST_EVENT_AUDIT);
        
        if (ppwszOptionalStatusText)
        {
            SHStrDup(L"Welcome! Windows Hello for Business is being configured for your account.", ppwszOptionalStatusText);
        }
        if (pcpsiOptionalStatusIcon)
        {
            *pcpsiOptionalStatusIcon = CPSI_SUCCESS;
        }
    }
    else
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"ReportResult: Failed logon - incrementing failure count");
        
        // Failed logon
        m_dwFailedAttempts++;
        _LogSecurityEvent(L"LogonFailed", L"User logon failed", NIST_EVENT_ERROR);
        
        if (ppwszOptionalStatusText)
        {
            SHStrDup(L"Logon failed. Please contact your administrator.", ppwszOptionalStatusText);
        }
        if (pcpsiOptionalStatusIcon)
        {
            *pcpsiOptionalStatusIcon = CPSI_ERROR;
        }
    }
    
    return S_OK;
}

// ICredentialProviderCredential2
STDMETHODIMP COIDCCredential::GetUserSid(PWSTR* ppszSid)
{
    HRESULT hr = E_FAIL;
    
    if (!m_wstrUserSid.empty())
    {
        hr = SHStrDup(m_wstrUserSid.c_str(), ppszSid);
    }
    
    return hr;
}

// Private helper methods
HRESULT COIDCCredential::_AuthenticateWithAzureAD()
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_AuthenticateWithAzureAD: Starting simplified authentication for testing");
    
    HRESULT hr = S_OK;
    
    // Get username 
    PWSTR pwszUsername = m_rgFieldStrings[OIDCFI_USERNAME];
    
    if (!pwszUsername || wcslen(pwszUsername) == 0)
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_AuthenticateWithAzureAD: No username provided");
        return E_INVALIDARG;
    }
    
    WCHAR szLog[512];
    swprintf_s(szLog, L"_AuthenticateWithAzureAD: Starting hybrid OIDC authentication for user %s", pwszUsername);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    // Step 1: Launch browser for OIDC authentication
    hr = _LaunchOIDCBrowserAuthentication(pwszUsername);
    if (FAILED(hr))
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_AuthenticateWithAzureAD: Browser authentication failed");
        return hr;
    }
    
    // Step 2: Wait for authentication completion and capture token
    std::wstring accessToken;
    hr = _WaitForOIDCToken(accessToken);
    if (FAILED(hr))
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_AuthenticateWithAzureAD: Failed to obtain OIDC token");
        return hr;
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_AuthenticateWithAzureAD: OIDC token obtained successfully");
    
    // Step 3: Exchange OIDC token for Windows credentials
    hr = _ExchangeTokenForWindowsCredentials(accessToken, pwszUsername);
    if (FAILED(hr))
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_AuthenticateWithAzureAD: Failed to exchange token for Windows credentials");
        return hr;
    }
    
    // Store authentication results
    m_bMFACompleted = TRUE;
    m_wstrUsername = pwszUsername;
    
    // Store domain information
    PWSTR pwszDomain = wcschr(pwszUsername, L'@');
    if (pwszDomain)
    {
        m_wstrDomain = pwszDomain + 1;
        swprintf_s(szLog, L"_AuthenticateWithAzureAD: Domain extracted: %s", m_wstrDomain.c_str());
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    }
    else
    {
        m_wstrDomain = L""; // Local account or different format
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"_AuthenticateWithAzureAD: No domain found in username");
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_AuthenticateWithAzureAD: Hybrid OIDC authentication completed successfully");
    return hr;
}

HRESULT COIDCCredential::_InitiateWHFBEnrollment()
{
    HRESULT hr = S_OK;
    
    if (!m_bWHFBEnrollmentStarted)
    {
        CWHFBManager whfbManager;
        hr = whfbManager.StartEnrollment(m_wstrUsername.c_str(), m_wstrUserSid.c_str());
        
        if (SUCCEEDED(hr))
        {
            m_bWHFBEnrollmentStarted = TRUE;
            _LogSecurityEvent(L"WHFBEnrollmentStarted", L"Windows Hello for Business enrollment initiated", NIST_EVENT_INFO);
        }
        else
        {
            _LogSecurityEvent(L"WHFBEnrollmentFailed", L"Failed to start WHFB enrollment", NIST_EVENT_ERROR);
        }
    }
    
    return hr;
}

HRESULT COIDCCredential::_CreateLogonToken(PWSTR* ppwszUsername, PWSTR* ppwszDomain)
{
    HRESULT hr = S_OK;
    
    if (ppwszUsername)
    {
        hr = SHStrDup(m_wstrUsername.c_str(), ppwszUsername);
    }
    
    if (SUCCEEDED(hr) && ppwszDomain)
    {
        hr = SHStrDup(m_wstrDomain.c_str(), ppwszDomain);
    }
    
    return hr;
}

HRESULT COIDCCredential::_DisablePasswordProvider()
{
    HRESULT hr = S_OK;
    HKEY hKey = nullptr;
    
    // Mark that password provider should be hidden for this user
    WCHAR szRegPath[512];
    StringCchPrintf(szRegPath, ARRAYSIZE(szRegPath), 
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\Credential Providers\\{60b78e88-ead8-445c-9cfd-0b87f74ea6cd}\\%s", 
        m_wstrUserSid.c_str());
    
    if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, szRegPath, 0, nullptr, 
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        DWORD dwDisabled = 1;
        RegSetValueEx(hKey, L"Disabled", 0, REG_DWORD, (LPBYTE)&dwDisabled, sizeof(dwDisabled));
        RegCloseKey(hKey);
        
        _LogSecurityEvent(L"PasswordProviderDisabled", L"Password provider disabled for user", NIST_EVENT_INFO);
    }
    else
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        _LogSecurityEvent(L"PasswordProviderDisableFailed", L"Failed to disable password provider", NIST_EVENT_WARNING);
    }
    
    return hr;
}

HRESULT COIDCCredential::_ValidateNISTCompliance()
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_ValidateNISTCompliance: Starting NIST compliance validation");
    
    HRESULT hr = S_OK;
    
    WCHAR szLog[256];
    swprintf_s(szLog, L"_ValidateNISTCompliance: Current failed attempts: %d, max allowed: %d", m_dwFailedAttempts, NIST_MAX_LOGIN_ATTEMPTS);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    // Check failed attempts limit
    if (m_dwFailedAttempts >= NIST_MAX_LOGIN_ATTEMPTS)
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ValidateNISTCompliance: Maximum login attempts exceeded");
        _LogSecurityEvent(L"MaxAttemptsExceeded", L"Maximum login attempts exceeded", NIST_EVENT_ERROR);
        return E_ACCESSDENIED;
    }
    
    // Check session timeout
    FILETIME ftCurrent;
    GetSystemTimeAsFileTime(&ftCurrent);
    
    ULARGE_INTEGER uliCurrent, uliLast;
    uliCurrent.LowPart = ftCurrent.dwLowDateTime;
    uliCurrent.HighPart = ftCurrent.dwHighDateTime;
    uliLast.LowPart = m_ftLastAttempt.dwLowDateTime;
    uliLast.HighPart = m_ftLastAttempt.dwHighDateTime;
    
    // Convert to minutes
    ULONGLONG ullMinutesDiff = (uliCurrent.QuadPart - uliLast.QuadPart) / (10000000ULL * 60);
    
    swprintf_s(szLog, L"_ValidateNISTCompliance: Minutes since last attempt: %llu, failed attempts: %d", ullMinutesDiff, m_dwFailedAttempts);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    if (ullMinutesDiff < 1 && m_dwFailedAttempts > 0) // Prevent rapid attempts
    {
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"_ValidateNISTCompliance: Rapid authentication attempts prevented - must wait 1 minute between attempts");
        _LogSecurityEvent(L"RapidAttemptsPrevented", L"Rapid authentication attempts prevented", NIST_EVENT_WARNING);
        return E_ACCESSDENIED;
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_ValidateNISTCompliance: NIST compliance validation passed");
    return hr;
}

HRESULT COIDCCredential::_LogSecurityEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType)
{
    HRESULT hr = S_OK;
    
    // Create event log entry
    HANDLE hEventLog = RegisterEventSource(nullptr, L"OIDCCredentialProvider");
    if (hEventLog)
    {
        PCWSTR rgpwszStrings[] = { pszEvent, pszDetails, m_wstrUsername.c_str() };
        
        WORD wEventType = EVENTLOG_INFORMATION_TYPE;
        switch (dwEventType)
        {
        case NIST_EVENT_WARNING:
            wEventType = EVENTLOG_WARNING_TYPE;
            break;
        case NIST_EVENT_ERROR:
            wEventType = EVENTLOG_ERROR_TYPE;
            break;
        case NIST_EVENT_AUDIT:
            wEventType = EVENTLOG_AUDIT_SUCCESS;
            break;
        }
        
        ReportEvent(hEventLog, wEventType, 0, 0, nullptr, 3, 0, rgpwszStrings, nullptr);
        DeregisterEventSource(hEventLog);
    }
    
    // Also log to file for NIST compliance (using dynamic path)
    std::wstring securityLogPath = GetAuditLogPath() + L"security.log";
    HANDLE hFile = CreateFileW(securityLogPath.c_str(),
        GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    
    if (hFile != INVALID_HANDLE_VALUE)
    {
        SetFilePointer(hFile, 0, nullptr, FILE_END);
        
        SYSTEMTIME st;
        GetSystemTime(&st);
        
        WCHAR szLogEntry[1024];
        StringCchPrintf(szLogEntry, ARRAYSIZE(szLogEntry),
            L"%04d-%02d-%02d %02d:%02d:%02d UTC [%s] %s - %s - User: %s\r\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
            (dwEventType == NIST_EVENT_ERROR) ? L"ERROR" :
            (dwEventType == NIST_EVENT_WARNING) ? L"WARN" :
            (dwEventType == NIST_EVENT_AUDIT) ? L"AUDIT" : L"INFO",
            pszEvent, pszDetails, m_wstrUsername.c_str());
        
        DWORD dwBytesWritten;
        WriteFile(hFile, szLogEntry, wcslen(szLogEntry) * sizeof(WCHAR), &dwBytesWritten, nullptr);
        CloseHandle(hFile);
    }
    
    return hr;
}

HRESULT COIDCCredential::_GetFieldString(DWORD dwFieldID, PWSTR* ppwsz)
{
    HRESULT hr = E_INVALIDARG;
    
    if (dwFieldID < OIDCFI_NUM_FIELDS && ppwsz)
    {
        if (m_rgFieldStrings[dwFieldID])
        {
            hr = SHStrDup(m_rgFieldStrings[dwFieldID], ppwsz);
        }
        else
        {
            hr = SHStrDup(L"", ppwsz);
        }
    }
    
    return hr;
}

HRESULT COIDCCredential::_SetFieldString(DWORD dwFieldID, PCWSTR pwzValue)
{
    HRESULT hr = E_INVALIDARG;
    
    if (dwFieldID < OIDCFI_NUM_FIELDS)
    {
        if (m_rgFieldStrings[dwFieldID])
        {
            // Secure clear if it's a password field
            if (dwFieldID == OIDCFI_PASSWORD)
            {
                SecureZeroMemory(m_rgFieldStrings[dwFieldID], 
                    wcslen(m_rgFieldStrings[dwFieldID]) * sizeof(WCHAR));
            }
            CoTaskMemFree(m_rgFieldStrings[dwFieldID]);
            m_rgFieldStrings[dwFieldID] = nullptr;
        }
        
        if (pwzValue)
        {
            hr = SHStrDup(pwzValue, &m_rgFieldStrings[dwFieldID]);
            
            // Store password separately for security
            if (SUCCEEDED(hr) && dwFieldID == OIDCFI_PASSWORD)
            {
                m_wstrTempPassword = pwzValue;
            }
        }
        else
        {
            hr = S_OK;
        }
    }
    
    return hr;
}

void COIDCCredential::_ClearFields()
{
    for (DWORD i = 0; i < OIDCFI_NUM_FIELDS; i++)
    {
        if (m_rgFieldStrings[i])
        {
            // Secure clear password fields
            if (i == OIDCFI_PASSWORD)
            {
                SecureZeroMemory(m_rgFieldStrings[i], 
                    wcslen(m_rgFieldStrings[i]) * sizeof(WCHAR));
            }
            CoTaskMemFree(m_rgFieldStrings[i]);
            m_rgFieldStrings[i] = nullptr;
        }
    }
}

BOOL COIDCCredential::_IsComplexPassword(PCWSTR pszPassword)
{
    if (!pszPassword || wcslen(pszPassword) < NIST_PASSWORD_MIN_LENGTH)
    {
        return FALSE;
    }
    
    BOOL bHasUpper = FALSE, bHasLower = FALSE, bHasDigit = FALSE, bHasSpecial = FALSE;
    
    for (const WCHAR* pwch = pszPassword; *pwch; pwch++)
    {
        if (iswupper(*pwch)) bHasUpper = TRUE;
        else if (iswlower(*pwch)) bHasLower = TRUE;
        else if (iswdigit(*pwch)) bHasDigit = TRUE;
        else if (iswpunct(*pwch) || *pwch == L' ') bHasSpecial = TRUE;
    }
    
    // NIST 800-171 requires complex passwords
    return bHasUpper && bHasLower && bHasDigit && bHasSpecial;
}

HRESULT COIDCCredential::_SecureZeroPassword()
{
    if (!m_wstrTempPassword.empty())
    {
        SecureZeroMemory(const_cast<WCHAR*>(m_wstrTempPassword.data()), 
            m_wstrTempPassword.length() * sizeof(WCHAR));
        m_wstrTempPassword.clear();
    }
    
    if (m_rgFieldStrings[OIDCFI_PASSWORD])
    {
        SecureZeroMemory(m_rgFieldStrings[OIDCFI_PASSWORD], 
            wcslen(m_rgFieldStrings[OIDCFI_PASSWORD]) * sizeof(WCHAR));
    }
    
    return S_OK;
}

// Launch browser for OIDC authentication
HRESULT COIDCCredential::_LaunchOIDCBrowserAuthentication(PCWSTR pwszUsername)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_LaunchOIDCBrowserAuthentication: Starting browser authentication");
    
    // Azure AD OIDC configuration
    std::wstring clientId = AZURE_CLIENT_ID;
    std::wstring tenantId = L"common"; // Or specific tenant ID
    std::wstring redirectUri = L"http://localhost:8080/callback";
    std::wstring scope = L"openid profile User.Read";
    
    // Build authorization URL
    std::wstring authUrl = L"https://login.microsoftonline.com/" + tenantId + L"/oauth2/v2.0/authorize";
    authUrl += L"?client_id=" + clientId;
    authUrl += L"&response_type=code";
    authUrl += L"&redirect_uri=" + redirectUri;
    authUrl += L"&scope=" + scope;
    authUrl += L"&state=oidc-credential-provider";
    authUrl += L"&login_hint=" + std::wstring(pwszUsername);
    
    // Log the complete URL for debugging
    WCHAR szLog[2048];
    swprintf_s(szLog, L"_LaunchOIDCBrowserAuthentication: Launching browser with URL: %s", authUrl.c_str());
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    // Start local HTTP server to capture callback
    HRESULT hr = _StartCallbackServer();
    if (FAILED(hr))
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_LaunchOIDCBrowserAuthentication: Failed to start callback server");
        return hr;
    }
    
    // Try multiple methods to launch browser since credential providers run in restricted context
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_LaunchOIDCBrowserAuthentication: Attempting to launch browser via ShellExecute");
    
    // Method 1: Try ShellExecute
    HINSTANCE hResult = ShellExecute(NULL, L"open", authUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)hResult > 32)
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_LaunchOIDCBrowserAuthentication: Browser launched successfully via ShellExecute");
        return S_OK;
    }
    
    // Method 2: Try ShellExecute with "http" verb
    WriteEventLog(EVENTLOG_WARNING_TYPE, L"_LaunchOIDCBrowserAuthentication: ShellExecute failed, trying with http verb");
    hResult = ShellExecute(NULL, L"http", authUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)hResult > 32)
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_LaunchOIDCBrowserAuthentication: Browser launched successfully via http verb");
        return S_OK;
    }
    
    // Method 3: Try CreateProcess with rundll32
    WriteEventLog(EVENTLOG_WARNING_TYPE, L"_LaunchOIDCBrowserAuthentication: ShellExecute failed, trying CreateProcess with rundll32");
    
    std::wstring cmdLine = L"rundll32.exe url.dll,FileProtocolHandler \"" + authUrl + L"\"";
    
    STARTUPINFO si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    
    if (CreateProcess(NULL, const_cast<LPWSTR>(cmdLine.c_str()), NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
    {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_LaunchOIDCBrowserAuthentication: Browser launched successfully via CreateProcess");
        return S_OK;
    }
    
    // Method 4: Log detailed error and try copying URL to clipboard as fallback
    DWORD dwError = GetLastError();
    swprintf_s(szLog, L"_LaunchOIDCBrowserAuthentication: All browser launch methods failed. LastError=%d. URL copied to debug log.", dwError);
    WriteEventLog(EVENTLOG_ERROR_TYPE, szLog);
    
    _StopCallbackServer();
    return E_FAIL;
}

// Wait for OIDC token from browser callback
HRESULT COIDCCredential::_WaitForOIDCToken(std::wstring& accessToken)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_WaitForOIDCToken: Waiting for authentication callback");
    
    // Wait for callback with timeout (60 seconds to allow user to authenticate)
    DWORD timeout = 60000;
    DWORD startTime = GetTickCount();
    
    while (GetTickCount() - startTime < timeout)
    {
        if (!m_serverRunning || m_serverSocket == INVALID_SOCKET) {
            WriteEventLog(EVENTLOG_ERROR_TYPE, L"_WaitForOIDCToken: Server not running");
            return E_FAIL;
        }

        // Check for incoming connections with select() for timeout
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(m_serverSocket, &readfds);
        
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 100000; // 100ms
        
        int result = select(0, &readfds, NULL, NULL, &tv);
        
        if (result > 0 && FD_ISSET(m_serverSocket, &readfds)) {
            // Accept incoming connection
            SOCKET clientSocket = accept(m_serverSocket, NULL, NULL);
            if (clientSocket != INVALID_SOCKET) {
                WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_WaitForOIDCToken: Received HTTP connection");
                
                // Read HTTP request
                char buffer[4096];
                int bytesReceived = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
                
                if (bytesReceived > 0) {
                    buffer[bytesReceived] = '\0';
                    std::string request(buffer);
                    
                    // Parse authorization code from request
                    std::string authCode;
                    size_t codePos = request.find("code=");
                    if (codePos != std::string::npos) {
                        codePos += 5; // Skip "code="
                        size_t endPos = request.find_first_of("& \r\n", codePos);
                        if (endPos == std::string::npos) endPos = request.length();
                        authCode = request.substr(codePos, endPos - codePos);
                        
                        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_WaitForOIDCToken: Authorization code extracted from callback");
                        
                        // Send success response to browser
                        std::string response = 
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/html\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "<html><body>"
                            "<h2>Authentication Successful</h2>"
                            "<p>You can close this window and return to the login screen.</p>"
                            "<script>setTimeout(function(){window.close();}, 3000);</script>"
                            "</body></html>";
                        
                        send(clientSocket, response.c_str(), response.length(), 0);
                        closesocket(clientSocket);
                        
                        // Convert auth code to wide string and exchange for token
                        int wideLen = MultiByteToWideChar(CP_UTF8, 0, authCode.c_str(), -1, nullptr, 0);
                        std::wstring wideAuthCode(wideLen - 1, 0);
                        MultiByteToWideChar(CP_UTF8, 0, authCode.c_str(), -1, &wideAuthCode[0], wideLen);
                        
                        // Exchange authorization code for access token
                        HRESULT hr = _ExchangeCodeForToken(wideAuthCode, accessToken);
                        if (SUCCEEDED(hr)) {
                            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_WaitForOIDCToken: Access token obtained successfully");
                            _StopCallbackServer();
                            return S_OK;
                        } else {
                            WriteEventLog(EVENTLOG_ERROR_TYPE, L"_WaitForOIDCToken: Failed to exchange code for token");
                            _StopCallbackServer();
                            return hr;
                        }
                    }
                    else {
                        // Check for error parameter
                        if (request.find("error=") != std::string::npos) {
                            WriteEventLog(EVENTLOG_WARNING_TYPE, L"_WaitForOIDCToken: Authentication cancelled or failed");
                            
                            // Send error response
                            std::string response = 
                                "HTTP/1.1 200 OK\r\n"
                                "Content-Type: text/html\r\n"
                                "Connection: close\r\n"
                                "\r\n"
                                "<html><body>"
                                "<h2>Authentication Failed</h2>"
                                "<p>Please try again or contact support.</p>"
                                "<script>setTimeout(function(){window.close();}, 3000);</script>"
                                "</body></html>";
                            
                            send(clientSocket, response.c_str(), response.length(), 0);
                            closesocket(clientSocket);
                            _StopCallbackServer();
                            return E_ABORT;
                        }
                    }
                }
                
                closesocket(clientSocket);
            }
        }
        else if (result == SOCKET_ERROR) {
            WriteEventLog(EVENTLOG_ERROR_TYPE, L"_WaitForOIDCToken: Socket error during select");
            _StopCallbackServer();
            return E_FAIL;
        }
        
        // Check if user cancelled (this could be set by UI or other means)
        if (m_authCancelled) {
            WriteEventLog(EVENTLOG_WARNING_TYPE, L"_WaitForOIDCToken: Authentication cancelled by user");
            _StopCallbackServer();
            return E_ABORT;
        }
    }
    
    WriteEventLog(EVENTLOG_ERROR_TYPE, L"_WaitForOIDCToken: Authentication timeout");
    _StopCallbackServer();
    return E_TIMEOUT;
}

// Exchange OIDC token for Windows credentials
HRESULT COIDCCredential::_ExchangeTokenForWindowsCredentials(const std::wstring& accessToken, PCWSTR pwszUsername)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_ExchangeTokenForWindowsCredentials: Starting token exchange");
    
    // For OIDC compliance, we need to:
    // 1. Validate the token with Azure AD
    // 2. Get user information and group memberships
    // 3. Create appropriate Windows credentials
    
    // TODO: Implement proper token validation with Azure AD Graph API
    // For now, simulate successful validation
    
    WCHAR szLog[512];
    swprintf_s(szLog, L"_ExchangeTokenForWindowsCredentials: Processing token for user %s", pwszUsername);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    // Generate user SID (in real implementation, get from Azure AD)
    m_wstrUserSid = L"S-1-5-21-1234567890-1234567890-1234567890-1001";
    
    // Store authentication token for later use
    m_wstrAccessToken = accessToken;
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_ExchangeTokenForWindowsCredentials: Token exchange completed successfully");
    return S_OK;
}

// Helper functions for HTTP server (working implementations)
HRESULT COIDCCredential::_StartCallbackServer()
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_StartCallbackServer: Starting HTTP callback server on port 8080");
    
    // Initialize Winsock
    WSADATA wsaData;
    int iResult = WSAStartup(MAKEWORD(2,2), &wsaData);
    if (iResult != 0) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_StartCallbackServer: WSAStartup failed");
        return E_FAIL;
    }

    // Create socket
    m_serverSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (m_serverSocket == INVALID_SOCKET) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_StartCallbackServer: socket creation failed");
        WSACleanup();
        return E_FAIL;
    }

    // Set socket to non-blocking mode for timeout capability
    u_long mode = 1;
    ioctlsocket(m_serverSocket, FIONBIO, &mode);

    // Setup address
    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(8080);

    // Bind socket
    if (bind(m_serverSocket, (SOCKADDR*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_StartCallbackServer: bind failed");
        closesocket(m_serverSocket);
        WSACleanup();
        return E_FAIL;
    }

    // Start listening
    if (listen(m_serverSocket, SOMAXCONN) == SOCKET_ERROR) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_StartCallbackServer: listen failed");
        closesocket(m_serverSocket);
        WSACleanup();
        return E_FAIL;
    }

    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_StartCallbackServer: HTTP server started successfully on port 8080");
    m_serverRunning = TRUE;
    return S_OK;
}

void COIDCCredential::_StopCallbackServer()
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_StopCallbackServer: Stopping HTTP callback server");
    
    if (m_serverSocket != INVALID_SOCKET) {
        closesocket(m_serverSocket);
        m_serverSocket = INVALID_SOCKET;
    }
    
    WSACleanup();
    m_serverRunning = FALSE;
}

HRESULT COIDCCredential::_ExchangeCodeForToken(const std::wstring& authCode, std::wstring& accessToken)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_ExchangeCodeForToken: Exchanging authorization code for access token");
    
    // Prepare token request URL
    std::wstring tokenUrl = L"https://login.microsoftonline.com/common/oauth2/v2.0/token";
    
    // Create request body
    std::wstring requestBody = L"client_id=" + std::wstring(AZURE_CLIENT_ID);
    requestBody += L"&scope=https://graph.microsoft.com/.default";
    requestBody += L"&code=" + authCode;
    requestBody += L"&redirect_uri=http://localhost:8080/callback";
    requestBody += L"&grant_type=authorization_code";
    
    // Use WinHTTP to make the request
    HINTERNET hSession = WinHttpOpen(L"OIDCProvider/1.0", 
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Failed to open WinHTTP session");
        return E_FAIL;
    }

    HINTERNET hConnect = WinHttpConnect(hSession, L"login.microsoftonline.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Failed to connect to Azure AD");
        WinHttpCloseHandle(hSession);
        return E_FAIL;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", L"/common/oauth2/v2.0/token",
                                            NULL, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Failed to create request");
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return E_FAIL;
    }

    // Add headers
    WinHttpAddRequestHeaders(hRequest, L"Content-Type: application/x-www-form-urlencoded", -1,
                            WINHTTP_ADDREQ_FLAG_ADD);

    // Convert request body to UTF-8
    int bodyLen = WideCharToMultiByte(CP_UTF8, 0, requestBody.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string utf8Body(bodyLen - 1, 0);
    WideCharToMultiByte(CP_UTF8, 0, requestBody.c_str(), -1, &utf8Body[0], bodyLen, nullptr, nullptr);

    // Send request
    BOOL bResult = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                      (LPVOID)utf8Body.c_str(), utf8Body.length(),
                                      utf8Body.length(), 0);

    if (!bResult) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Failed to send request");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return E_FAIL;
    }

    // Receive response
    bResult = WinHttpReceiveResponse(hRequest, NULL);
    if (!bResult) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Failed to receive response");
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return E_FAIL;
    }

    // Read response data
    DWORD dwSize = 0;
    std::string responseData;

    do {
        // Check for available data
        if (!WinHttpQueryDataAvailable(hRequest, &dwSize)) {
            WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Error in WinHttpQueryDataAvailable");
            break;
        }

        // Read data
        if (dwSize > 0) {
            std::vector<char> buffer(dwSize + 1);
            ZeroMemory(&buffer[0], dwSize + 1);

            DWORD dwDownloaded = 0;
            if (!WinHttpReadData(hRequest, &buffer[0], dwSize, &dwDownloaded)) {
                WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Error in WinHttpReadData");
                break;
            }

            responseData.append(&buffer[0], dwDownloaded);
        }
    } while (dwSize > 0);

    // Clean up WinHTTP handles
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    // Parse JSON response to extract access token
    // Simple JSON parsing - look for "access_token":"..."
    std::string searchStr = "\"access_token\":\"";
    size_t startPos = responseData.find(searchStr);
    
    if (startPos == std::string::npos) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Access token not found in response");
        return E_FAIL;
    }

    startPos += searchStr.length();
    size_t endPos = responseData.find("\"", startPos);
    
    if (endPos == std::string::npos) {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"_ExchangeCodeForToken: Malformed access token in response");
        return E_FAIL;
    }

    std::string tokenStr = responseData.substr(startPos, endPos - startPos);
    
    // Convert to wide string
    int wideLen = MultiByteToWideChar(CP_UTF8, 0, tokenStr.c_str(), -1, nullptr, 0);
    accessToken.resize(wideLen - 1);
    MultiByteToWideChar(CP_UTF8, 0, tokenStr.c_str(), -1, &accessToken[0], wideLen);

    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"_ExchangeCodeForToken: Successfully obtained access token");
    
    return S_OK;
}
