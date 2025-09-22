#pragma once
#include "framework.h"
#include "OIDCCredential.h"
#include "EnterpriseCompliance.h"

class COIDCCredentialProvider : 
    public ICredentialProvider,
    public ICredentialProviderSetUserArray
{
public:
    // IUnknown
    STDMETHOD_(ULONG, AddRef)();
    STDMETHOD_(ULONG, Release)();
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);

    // ICredentialProvider
    STDMETHOD(SetUsageScenario)(CREDENTIAL_PROVIDER_USAGE_SCENARIO cpus, DWORD dwFlags);
    STDMETHOD(SetSerialization)(const CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs);
    STDMETHOD(Advise)(ICredentialProviderEvents* pcpe, UINT_PTR upAdviseContext);
    STDMETHOD(UnAdvise)();
    STDMETHOD(GetFieldDescriptorCount)(DWORD* pdwCount);
    STDMETHOD(GetFieldDescriptorAt)(DWORD dwIndex, CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR** ppcpfd);
    STDMETHOD(GetCredentialCount)(DWORD* pdwCount, DWORD* pdwDefault, BOOL* pbAutoLogonWithDefault);
    STDMETHOD(GetCredentialAt)(DWORD dwIndex, ICredentialProviderCredential** ppcpc);

    // ICredentialProviderSetUserArray
    STDMETHOD(SetUserArray)(ICredentialProviderUserArray* users);

    // Azure AD configuration accessors
    PCWSTR GetTenantId() const { return m_wstrTenantId.c_str(); }
    PCWSTR GetClientId() const { return m_wstrClientId.c_str(); }
    PCWSTR GetClientSecret() const { return m_wstrClientSecret.c_str(); }

    // Display configuration accessors
    std::wstring GetIconPath() const { return m_wstrIconPath; }

    // Constructor/Destructor
    COIDCCredentialProvider();
    virtual ~COIDCCredentialProvider();

private:
    // Helper methods
    HRESULT _EnumerateCredentials();
    HRESULT _CreateFirstTimeUserCredential();
    HRESULT _CreateUserSpecificCredential(const CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs);
    HRESULT _CheckFirstTimeLoginRequired();
    BOOL _IsUserFirstTimeLogin(PCWSTR pszUsername);
    HRESULT _InitializeComplianceModule();
    HRESULT _LoadConfiguration();
    HRESULT _LoadDisplayConfiguration();  // New method for configurable display
    HRESULT _CreateDynamicFieldDescriptors(); // Create field descriptors from config
    void _CleanupDynamicFieldDescriptors(); // Cleanup dynamic descriptors

    // Member variables
    LONG m_cRef;                                           // Reference count
    CREDENTIAL_PROVIDER_USAGE_SCENARIO m_cpus;             // Usage scenario
    ICredentialProviderEvents* m_pCredProviderEvents;      // Event interface
    UINT_PTR m_upAdviseContext;                           // Advise context
    ICredentialProviderUserArray* m_pUserArray;           // User array
    
    // Credentials
    COIDCCredential* m_pCredential;                        // Our credential
    DWORD m_dwCredentialCount;                            // Number of credentials
    
    // Compliance and security
    std::unique_ptr<CEnterpriseCompliance> m_pCompliance;  // Enterprise compliance module
    
    // Configuration
    std::wstring m_wstrTenantId;                          // Azure AD Tenant ID
    std::wstring m_wstrClientId;                          // Azure AD Client ID
    std::wstring m_wstrClientSecret;                      // Azure AD Client Secret
    
    // Display configuration (configurable via registry)
    std::wstring m_wstrDisplayName;                       // Configurable display name
    std::wstring m_wstrIconPath;                          // Configurable icon path
    std::wstring m_wstrProviderDescription;               // Configurable description
    
    // Dynamic field descriptors (built from configuration)
    CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* m_rgFieldDescriptors; // Dynamic field descriptors
    PWSTR* m_rgpwszFieldStrings;                          // Dynamic field strings
    
    // Security tracking
    std::map<std::wstring, DWORD> m_mapFailedAttempts;    // Track failed login attempts
    std::mutex m_mutexSecurity;                           // Thread safety for security operations
};

// Field descriptors - Configured for user-specific OIDC authentication
static const CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR s_rgCredProvFieldDescriptors[] =
{
    { OIDCFI_TILEIMAGE,      CPFT_TILE_IMAGE,    const_cast<LPWSTR>(L"Image"),           CPFG_CREDENTIAL_PROVIDER_LOGO },
    { OIDCFI_LABEL,          CPFT_LARGE_TEXT,    const_cast<LPWSTR>(L"OIDC Login"),      CPFG_CREDENTIAL_PROVIDER_LABEL },
    { OIDCFI_USERNAME,       CPFT_EDIT_TEXT,     const_cast<LPWSTR>(L"Username"),        CPFG_LOGON_USERNAME },
    { OIDCFI_PASSWORD,       CPFT_PASSWORD_TEXT, const_cast<LPWSTR>(L"Password"),        CPFG_LOGON_PASSWORD },
    { OIDCFI_SUBMIT,         CPFT_SUBMIT_BUTTON, const_cast<LPWSTR>(L"Login"),           CPFG_LOGON_SUBMIT },
    { OIDCFI_FORGOT_PASSWORD, CPFT_COMMAND_LINK, const_cast<LPWSTR>(L"Contact IT for assistance"), CPFG_CREDENTIAL_PROVIDER_LINK },
};
