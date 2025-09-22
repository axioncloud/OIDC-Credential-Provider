#include "pch.h"
#include "OIDCCredentialProvider.h"
#include "OIDCAuthentication.h"
#include "WHFBManager.h"
#include "EventLogging.h"
#include "ConfigurationManager.h"
#include <wincred.h>
#include <strsafe.h>

COIDCCredentialProvider::COIDCCredentialProvider() :
    m_cRef(1),
    m_cpus(CPUS_INVALID),
    m_pCredProviderEvents(nullptr),
    m_upAdviseContext(0),
    m_pUserArray(nullptr),
    m_pCredential(nullptr),
    m_dwCredentialCount(0),
    m_rgFieldDescriptors(nullptr),
    m_rgpwszFieldStrings(nullptr)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider constructor called");
    
    DllAddRef();
    
    // Initialize compliance module
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider: Initializing compliance module");
    m_pCompliance = std::make_unique<CEnterpriseCompliance>();
    
    // Load configuration from registry
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider: Loading configuration");
    _LoadConfiguration();
    
    // Load display configuration (name, icon, etc.)
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider: Loading display configuration");
    _LoadDisplayConfiguration();
    
    // Create dynamic field descriptors based on configuration
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider: Creating field descriptors");
    _CreateDynamicFieldDescriptors();
    
    // Initialize audit logging
    if (m_pCompliance)
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider: Initializing audit logging");
        m_pCompliance->InitializeAuditLogging();
        m_pCompliance->LogEvent(L"OIDCCredentialProvider", L"Provider initialized", NIST_EVENT_INFO);
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider constructor completed successfully");
}

COIDCCredentialProvider::~COIDCCredentialProvider()
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider destructor called");
    
    if (m_pCredential)
    {
        m_pCredential->Release();
        m_pCredential = nullptr;
    }
    
    if (m_pUserArray)
    {
        m_pUserArray->Release();
        m_pUserArray = nullptr;
    }
    
    if (m_pCredProviderEvents)
    {
        m_pCredProviderEvents->Release();
        m_pCredProviderEvents = nullptr;
    }
    
    // Cleanup dynamic field descriptors
    _CleanupDynamicFieldDescriptors();
    
    if (m_pCompliance)
    {
        m_pCompliance->LogEvent(L"OIDCCredentialProvider", L"Provider destroyed", NIST_EVENT_INFO);
    }
    
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider destructor completed");
    DllRelease();
}

// IUnknown
STDMETHODIMP_(ULONG) COIDCCredentialProvider::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

STDMETHODIMP_(ULONG) COIDCCredentialProvider::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (!cRef)
    {
        delete this;
    }
    return cRef;
}

STDMETHODIMP COIDCCredentialProvider::QueryInterface(REFIID riid, void** ppv)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider::QueryInterface called");
    
    static const QITAB qit[] =
    {
        QITABENT(COIDCCredentialProvider, ICredentialProvider),
        QITABENT(COIDCCredentialProvider, ICredentialProviderSetUserArray),
        {0},
    };
    
    HRESULT hr = QISearch(this, qit, riid, ppv);
    
    if (SUCCEEDED(hr))
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProvider::QueryInterface succeeded");
    }
    else
    {
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"COIDCCredentialProvider::QueryInterface failed - interface not supported");
    }
    
    return hr;
}

// ICredentialProvider
STDMETHODIMP COIDCCredentialProvider::SetUsageScenario(
    CREDENTIAL_PROVIDER_USAGE_SCENARIO cpus,
    DWORD dwFlags)
{
    WCHAR szLog[256];
    swprintf_s(szLog, L"SetUsageScenario called with cpus=%d, dwFlags=0x%08X", cpus, dwFlags);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    UNREFERENCED_PARAMETER(dwFlags);
    
    HRESULT hr = S_OK;
    
    // Store the usage scenario
    m_cpus = cpus;
    
    // We only support logon scenarios for first-time users
    switch (cpus)
    {
    case CPUS_LOGON:
    case CPUS_UNLOCK_WORKSTATION:
        // These are the scenarios we support - create a default credential
        hr = _CreateFirstTimeUserCredential();
        if (SUCCEEDED(hr))
        {
            m_dwCredentialCount = 1;
            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"SetUsageScenario: Created default OIDC credential");
        }
        else
        {
            WCHAR szError[256];
            swprintf_s(szError, L"SetUsageScenario: Failed to create credential, HRESULT 0x%08X", hr);
            WriteEventLog(EVENTLOG_ERROR_TYPE, szError);
            m_dwCredentialCount = 0;
        }
        break;
    case CPUS_CHANGE_PASSWORD:
    case CPUS_CREDUI:
        // We don't support password changes or CredUI
        hr = E_NOTIMPL;
        break;
    default:
        hr = E_INVALIDARG;
        break;
    }
    
    if (SUCCEEDED(hr))
    {
        if (m_pCompliance)
        {
            m_pCompliance->LogEvent(L"SetUsageScenario", 
                (cpus == CPUS_LOGON) ? L"Logon scenario set" : L"Unlock scenario set", 
                NIST_EVENT_INFO);
        }
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"SetUsageScenario: Successfully set usage scenario");
    }
    else
    {
        WCHAR szError[256];
        swprintf_s(szError, L"SetUsageScenario: Failed with HRESULT 0x%08X", hr);
        WriteEventLog(EVENTLOG_ERROR_TYPE, szError);
    }
    
    return hr;
}

STDMETHODIMP COIDCCredentialProvider::SetSerialization(
    const CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"SetSerialization called");
    
    HRESULT hr = S_OK;
    
    // SetSerialization is called when Windows wants us to provide authentication
    // for a specific user. This is where user-specific tiles are created.
    
    if (pcpcs != nullptr)
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"SetSerialization: pcpcs is not null - creating user-specific credential");
        // We have a user to authenticate - this creates a user-specific tile
        // Clean up any existing credential
        if (m_pCredential)
        {
            m_pCredential->Release();
            m_pCredential = nullptr;
        }
        
        // Extract user information from the serialization
        PWSTR pszUsername = nullptr;
        PWSTR pszDomain = nullptr;
        
        if (pcpcs->cbSerialization > 0 && pcpcs->rgbSerialization != nullptr)
        {
            // For OIDC authentication, we need to create a credential that can
            // handle the specified user's authentication
            hr = _CreateUserSpecificCredential(pcpcs);
            
            if (SUCCEEDED(hr))
            {
                m_dwCredentialCount = 1;
                
                if (m_pCompliance)
                {
                    m_pCompliance->LogEvent(L"SetSerialization", 
                        L"User-specific OIDC credential created", NIST_EVENT_INFO);
                }
            }
        }
        else
        {
            // No specific user data - create a generic credential
            hr = _CreateFirstTimeUserCredential();
            if (SUCCEEDED(hr))
            {
                m_dwCredentialCount = 1;
            }
        }
    }
    else
    {
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"SetSerialization: pcpcs is null - creating default OIDC credential");
        // No serialization - create a default OIDC credential tile that users can use to login
        hr = _CreateFirstTimeUserCredential();
        if (SUCCEEDED(hr))
        {
            m_dwCredentialCount = 1;
            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"SetSerialization: Successfully created default OIDC credential");
        }
        else
        {
            WCHAR szError[256];
            swprintf_s(szError, L"SetSerialization: Failed to create default credential, HRESULT 0x%08X", hr);
            WriteEventLog(EVENTLOG_ERROR_TYPE, szError);
            m_dwCredentialCount = 0;
            
            if (m_pCredential)
            {
                m_pCredential->Release();
                m_pCredential = nullptr;
            }
        }
    }
    
    return hr;
}

STDMETHODIMP COIDCCredentialProvider::Advise(
    ICredentialProviderEvents* pcpe,
    UINT_PTR upAdviseContext)
{
    if (m_pCredProviderEvents != nullptr)
    {
        m_pCredProviderEvents->Release();
    }
    
    m_pCredProviderEvents = pcpe;
    if (m_pCredProviderEvents != nullptr)
    {
        m_pCredProviderEvents->AddRef();
    }
    
    m_upAdviseContext = upAdviseContext;
    
    return S_OK;
}

STDMETHODIMP COIDCCredentialProvider::UnAdvise()
{
    if (m_pCredProviderEvents)
    {
        m_pCredProviderEvents->Release();
        m_pCredProviderEvents = nullptr;
    }
    
    m_upAdviseContext = 0;
    
    return S_OK;
}

STDMETHODIMP COIDCCredentialProvider::GetFieldDescriptorCount(DWORD* pdwCount)
{
    *pdwCount = OIDCFI_NUM_FIELDS;
    return S_OK;
}

STDMETHODIMP COIDCCredentialProvider::GetFieldDescriptorAt(
    DWORD dwIndex,
    CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR** ppcpfd)
{
    HRESULT hr = E_INVALIDARG;
    
    if ((dwIndex < OIDCFI_NUM_FIELDS) && ppcpfd)
    {
        // Allocate and copy field descriptor
        *ppcpfd = (CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR*)CoTaskMemAlloc(sizeof(CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR));
        if (*ppcpfd)
        {
            hr = FieldDescriptorCopy(m_rgFieldDescriptors[dwIndex], *ppcpfd);
        }
        else
        {
            hr = E_OUTOFMEMORY;
        }
    }
    
    return hr;
}

STDMETHODIMP COIDCCredentialProvider::GetCredentialCount(
    DWORD* pdwCount,
    DWORD* pdwDefault,
    BOOL* pbAutoLogonWithDefault)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetCredentialCount called");
    
    HRESULT hr = S_OK;
    
    // Return the current credential count (set by SetSerialization)
    *pdwCount = m_dwCredentialCount;
    *pdwDefault = CREDENTIAL_PROVIDER_NO_DEFAULT;
    *pbAutoLogonWithDefault = FALSE;
    
    WCHAR szLog[256];
    swprintf_s(szLog, L"GetCredentialCount: Returning count=%d, default=%d, autoLogon=%s", 
               *pdwCount, *pdwDefault, *pbAutoLogonWithDefault ? L"TRUE" : L"FALSE");
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    return S_OK;
}

STDMETHODIMP COIDCCredentialProvider::GetCredentialAt(
    DWORD dwIndex,
    ICredentialProviderCredential** ppcpc)
{
    WCHAR szLog[256];
    swprintf_s(szLog, L"GetCredentialAt called with dwIndex=%d", dwIndex);
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, szLog);
    
    HRESULT hr = E_INVALIDARG;
    
    if ((dwIndex == 0) && ppcpc && m_pCredential)
    {
        hr = m_pCredential->QueryInterface(IID_PPV_ARGS(ppcpc));
        if (SUCCEEDED(hr))
        {
            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"GetCredentialAt: Successfully returned credential");
        }
        else
        {
            WCHAR szError[256];
            swprintf_s(szError, L"GetCredentialAt: QueryInterface failed with HRESULT 0x%08X", hr);
            WriteEventLog(EVENTLOG_ERROR_TYPE, szError);
        }
    }
    else
    {
        swprintf_s(szLog, L"GetCredentialAt: Invalid parameters - dwIndex=%d, ppcpc=%p, m_pCredential=%p", 
                   dwIndex, ppcpc, m_pCredential);
        WriteEventLog(EVENTLOG_WARNING_TYPE, szLog);
    }
    
    return hr;
}

// ICredentialProviderSetUserArray
STDMETHODIMP COIDCCredentialProvider::SetUserArray(ICredentialProviderUserArray* users)
{
    if (m_pUserArray)
    {
        m_pUserArray->Release();
    }
    
    m_pUserArray = users;
    if (m_pUserArray)
    {
        m_pUserArray->AddRef();
    }
    
    return S_OK;
}

// Private helper methods
HRESULT COIDCCredentialProvider::_CheckFirstTimeLoginRequired()
{
    HRESULT hr = S_OK;
    
    // Reset credential count
    m_dwCredentialCount = 0;
    
    // Clean up existing credential
    if (m_pCredential)
    {
        m_pCredential->Release();
        m_pCredential = nullptr;
    }
    
    // For user-specific tiles, we should not create generic credentials
    // Instead, let Windows handle user enumeration and we'll provide 
    // user-specific credentials when requested
    
    if (m_pUserArray)
    {
        DWORD dwUserCount = 0;
        hr = m_pUserArray->GetCount(&dwUserCount);
        
        if (SUCCEEDED(hr) && dwUserCount > 0)
        {
            // We have users - create a credential for the current context
            // This will appear as an option for existing users
            hr = _CreateFirstTimeUserCredential();
            if (SUCCEEDED(hr))
            {
                m_dwCredentialCount = 1;
            }
        }
    }
    else
    {
        // No user array - create a generic credential
        // This handles cases where we're not in a multi-user environment
        hr = _CreateFirstTimeUserCredential();
        if (SUCCEEDED(hr))
        {
            m_dwCredentialCount = 1;
        }
    }
    
    return hr;
}

HRESULT COIDCCredentialProvider::_CreateFirstTimeUserCredential()
{
    HRESULT hr = S_OK;
    
    // Create our custom credential
    m_pCredential = new(std::nothrow) COIDCCredential();
    
    if (m_pCredential)
    {
        hr = m_pCredential->Initialize(
            m_cpus,
            m_rgFieldDescriptors,
            OIDCFI_NUM_FIELDS,
            this
        );
        
        if (FAILED(hr))
        {
            m_pCredential->Release();
            m_pCredential = nullptr;
        }
        else
        {
            if (m_pCompliance)
            {
                m_pCompliance->LogEvent(L"_CreateFirstTimeUserCredential", 
                    L"First-time user credential created", NIST_EVENT_INFO);
            }
        }
    }
    else
    {
        hr = E_OUTOFMEMORY;
    }
    
    return hr;
}

BOOL COIDCCredentialProvider::_IsUserFirstTimeLogin(PCWSTR pszUserSid)
{
    // Check registry or file system to determine if this is a first-time login
    // This is a simplified implementation - you would check:
    // 1. If WHFB is already enrolled for this user
    // 2. If the user has completed first-time setup
    // 3. If the user has a flag indicating temporary password status
    
    BOOL bIsFirstTime = FALSE;
    HKEY hKey = nullptr;
    WCHAR szRegPath[512];
    
    // Check if WHFB is already set up for this user
    StringCchPrintfW(szRegPath, ARRAYSIZE(szRegPath), 
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WinBio\\Credential Provider\\%s", 
        pszUserSid);
    
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, szRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
    {
        // No WHFB setup found - this is likely a first-time user
        bIsFirstTime = TRUE;
    }
    else
    {
        // Check if our first-time setup flag exists
        DWORD dwSetupComplete = 0;
        DWORD dwSize = sizeof(dwSetupComplete);
        
        if (RegQueryValueExW(hKey, L"OIDCSetupComplete", nullptr, nullptr, 
            (LPBYTE)&dwSetupComplete, &dwSize) != ERROR_SUCCESS || dwSetupComplete == 0)
        {
            bIsFirstTime = TRUE;
        }
        
        RegCloseKey(hKey);
    }
    
    return bIsFirstTime;
}

HRESULT COIDCCredentialProvider::_LoadConfiguration()
{
    HRESULT hr = S_OK;
    
    try {
        // Load configuration using the new ConfigurationManager
        auto& configManager = OIDCCredentialProvider::ConfigurationManager::GetInstance();
        
        if (!configManager.IsConfigurationLoaded()) {
            WriteEventLog(EVENTLOG_WARNING_TYPE, L"Configuration not loaded, using defaults");
            if (m_pCompliance) {
                m_pCompliance->LogEvent(L"_LoadConfiguration", 
                    L"Configuration file not found, using defaults", NIST_EVENT_WARNING);
            }
        }
        
        // Load OIDC settings
        auto oidcSettings = configManager.GetOIDCSettings();
        m_wstrTenantId = oidcSettings.tenantId;
        m_wstrClientId = oidcSettings.clientId;
        m_wstrClientSecret = oidcSettings.clientSecret;
        
        // Log configuration status (without sensitive data)
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"Configuration loaded successfully");
        
        if (m_pCompliance) {
            std::wstring logMessage = L"Configuration loaded - Authority: " + oidcSettings.authority + 
                                     L", TenantId: " + oidcSettings.tenantId;
            m_pCompliance->LogEvent(L"_LoadConfiguration", logMessage.c_str(), NIST_EVENT_INFO);
        }
        
    } catch (const std::exception& ex) {
        hr = E_FAIL;
        
        std::wstring errorMsg = L"Failed to load configuration: ";
        try {
            // Convert exception message to wide string
            int len = MultiByteToWideChar(CP_UTF8, 0, ex.what(), -1, nullptr, 0);
            if (len > 0) {
                std::unique_ptr<wchar_t[]> wideMsg(new wchar_t[len]);
                if (MultiByteToWideChar(CP_UTF8, 0, ex.what(), -1, wideMsg.get(), len)) {
                    errorMsg += wideMsg.get();
                }
            }
        } catch (...) {
            errorMsg += L"Unknown error";
        }
        
        WriteEventLog(EVENTLOG_ERROR_TYPE, errorMsg.c_str());
        
        if (m_pCompliance) {
            m_pCompliance->LogEvent(L"_LoadConfiguration", errorMsg.c_str(), NIST_EVENT_ERROR);
        }
    }
    
    return hr;
}

HRESULT COIDCCredentialProvider::_CreateUserSpecificCredential(
    const CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs)
{
    HRESULT hr = S_OK;
    
    // Create our custom credential for the specific user
    m_pCredential = new(std::nothrow) COIDCCredential();
    
    if (m_pCredential)
    {
        hr = m_pCredential->Initialize(
            m_cpus,
            m_rgFieldDescriptors,
            OIDCFI_NUM_FIELDS,
            this
        );
        
        if (SUCCEEDED(hr) && pcpcs != nullptr)
        {
            // Extract user information and set up the credential for this specific user
            // This makes it appear as a user-specific authentication tile
            
            if (pcpcs->ulAuthenticationPackage == ULONG_MAX)
            {
                // This indicates we should create an authentication method for an existing user
                // The credential will appear as an option for that user's tile
                
                if (m_pCompliance)
                {
                    m_pCompliance->LogEvent(L"_CreateUserSpecificCredential", 
                        L"User-specific OIDC authentication tile created", NIST_EVENT_INFO);
                }
            }
        }
        
        if (FAILED(hr))
        {
            m_pCredential->Release();
            m_pCredential = nullptr;
        }
    }
    else
    {
        hr = E_OUTOFMEMORY;
    }

    return hr;
}

HRESULT COIDCCredentialProvider::_LoadDisplayConfiguration()
{
    HRESULT hr = S_OK;
    HKEY hKey = nullptr;
    
    // Set default values
    m_wstrDisplayName = L"OIDC Credential Provider";
    m_wstrIconPath = L"";
    m_wstrProviderDescription = L"OpenID Connect Authentication";
    
    // Load display configuration from registry
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, 
        OIDC_DISPLAY_PATH, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        WCHAR szBuffer[512];
        DWORD dwSize = sizeof(szBuffer);
        
        // Load Display Name
        if (RegQueryValueExW(hKey, L"DisplayName", nullptr, nullptr, 
            (LPBYTE)szBuffer, &dwSize) == ERROR_SUCCESS)
        {
            m_wstrDisplayName = szBuffer;
        }
        
        // Load Icon Path
        dwSize = sizeof(szBuffer);
        if (RegQueryValueExW(hKey, L"IconPath", nullptr, nullptr, 
            (LPBYTE)szBuffer, &dwSize) == ERROR_SUCCESS)
        {
            m_wstrIconPath = szBuffer;
        }
        
        // Load Provider Description
        dwSize = sizeof(szBuffer);
        if (RegQueryValueExW(hKey, L"Description", nullptr, nullptr, 
            (LPBYTE)szBuffer, &dwSize) == ERROR_SUCCESS)
        {
            m_wstrProviderDescription = szBuffer;
        }
        
        RegCloseKey(hKey);
        
        if (m_pCompliance)
        {
            m_pCompliance->LogEvent(L"_LoadDisplayConfiguration", 
                L"Display configuration loaded from registry", NIST_EVENT_INFO);
        }
    }
    else
    {
        // Create default registry entries for configuration
        HKEY hCreateKey = nullptr;
        DWORD dwDisposition;
        
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, OIDC_DISPLAY_PATH, 0, nullptr,
            REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hCreateKey, &dwDisposition) == ERROR_SUCCESS)
        {
            // Set default display name
            RegSetValueExW(hCreateKey, L"DisplayName", 0, REG_SZ,
                (LPBYTE)m_wstrDisplayName.c_str(),
                (DWORD)(m_wstrDisplayName.length() + 1) * sizeof(WCHAR));
            
            // Set default description
            RegSetValueExW(hCreateKey, L"Description", 0, REG_SZ,
                (LPBYTE)m_wstrProviderDescription.c_str(),
                (DWORD)(m_wstrProviderDescription.length() + 1) * sizeof(WCHAR));
            
            // Set relative icon path for dynamic resolution
            LPCWSTR pszIconPath = L"%SystemRoot%\\System32\\oidc_provider.ico";
            RegSetValueExW(hCreateKey, L"IconPath", 0, REG_EXPAND_SZ,
                (LPBYTE)pszIconPath,
                (DWORD)(wcslen(pszIconPath) + 1) * sizeof(WCHAR));
            
            RegCloseKey(hCreateKey);
            
            if (m_pCompliance)
            {
                m_pCompliance->LogEvent(L"_LoadDisplayConfiguration", 
                    L"Default display configuration created in registry", NIST_EVENT_INFO);
            }
        }
    }
    
    return hr;
}


HRESULT COIDCCredentialProvider::_CreateDynamicFieldDescriptors()
{
    HRESULT hr = S_OK;
    
    // Allocate memory for field descriptors
    m_rgFieldDescriptors = (CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR*)CoTaskMemAlloc(
        sizeof(CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR) * OIDCFI_NUM_FIELDS);
    
    // Allocate memory for field strings
    m_rgpwszFieldStrings = (PWSTR*)CoTaskMemAlloc(sizeof(PWSTR) * OIDCFI_NUM_FIELDS);
    
    if (m_rgFieldDescriptors && m_rgpwszFieldStrings)
    {
        // Initialize field strings
        for (DWORD i = 0; i < OIDCFI_NUM_FIELDS; i++)
        {
            m_rgpwszFieldStrings[i] = nullptr;
        }
        
        // Allocate and set field strings
        hr = SHStrDupW(L"Image", &m_rgpwszFieldStrings[OIDCFI_TILEIMAGE]);
        if (SUCCEEDED(hr))
        {
            hr = SHStrDupW(m_wstrDisplayName.c_str(), &m_rgpwszFieldStrings[OIDCFI_LABEL]);
        }
        if (SUCCEEDED(hr))
        {
            hr = SHStrDupW(L"Username", &m_rgpwszFieldStrings[OIDCFI_USERNAME]);
        }
        if (SUCCEEDED(hr))
        {
            hr = SHStrDupW(L"Password", &m_rgpwszFieldStrings[OIDCFI_PASSWORD]);
        }
        if (SUCCEEDED(hr))
        {
            hr = SHStrDupW(L"Login", &m_rgpwszFieldStrings[OIDCFI_SUBMIT]);
        }
        if (SUCCEEDED(hr))
        {
            hr = SHStrDupW(L"Contact IT for assistance", &m_rgpwszFieldStrings[OIDCFI_FORGOT_PASSWORD]);
        }
        
        if (SUCCEEDED(hr))
        {
            // Build field descriptors with configurable strings
            m_rgFieldDescriptors[OIDCFI_TILEIMAGE] = { OIDCFI_TILEIMAGE, CPFT_TILE_IMAGE, m_rgpwszFieldStrings[OIDCFI_TILEIMAGE], CPFG_CREDENTIAL_PROVIDER_LOGO };
            m_rgFieldDescriptors[OIDCFI_LABEL] = { OIDCFI_LABEL, CPFT_LARGE_TEXT, m_rgpwszFieldStrings[OIDCFI_LABEL], CPFG_CREDENTIAL_PROVIDER_LABEL };
            m_rgFieldDescriptors[OIDCFI_USERNAME] = { OIDCFI_USERNAME, CPFT_EDIT_TEXT, m_rgpwszFieldStrings[OIDCFI_USERNAME], CPFG_LOGON_USERNAME };
            m_rgFieldDescriptors[OIDCFI_PASSWORD] = { OIDCFI_PASSWORD, CPFT_PASSWORD_TEXT, m_rgpwszFieldStrings[OIDCFI_PASSWORD], CPFG_LOGON_PASSWORD };
            m_rgFieldDescriptors[OIDCFI_SUBMIT] = { OIDCFI_SUBMIT, CPFT_SUBMIT_BUTTON, m_rgpwszFieldStrings[OIDCFI_SUBMIT], CPFG_LOGON_SUBMIT };
            m_rgFieldDescriptors[OIDCFI_FORGOT_PASSWORD] = { OIDCFI_FORGOT_PASSWORD, CPFT_COMMAND_LINK, m_rgpwszFieldStrings[OIDCFI_FORGOT_PASSWORD], CPFG_CREDENTIAL_PROVIDER_LINK };
        }
        
        if (FAILED(hr))
        {
            _CleanupDynamicFieldDescriptors();
        }
    }
    else
    {
        hr = E_OUTOFMEMORY;
    }
    
    return hr;
}

void COIDCCredentialProvider::_CleanupDynamicFieldDescriptors()
{
    if (m_rgpwszFieldStrings)
    {
        for (DWORD i = 0; i < OIDCFI_NUM_FIELDS; i++)
        {
            if (m_rgpwszFieldStrings[i])
            {
                CoTaskMemFree(m_rgpwszFieldStrings[i]);
                m_rgpwszFieldStrings[i] = nullptr;
            }
        }
        CoTaskMemFree(m_rgpwszFieldStrings);
        m_rgpwszFieldStrings = nullptr;
    }
    
    if (m_rgFieldDescriptors)
    {
        CoTaskMemFree(m_rgFieldDescriptors);
        m_rgFieldDescriptors = nullptr;
    }
}