#pragma once
#include "framework.h"

// Forward declaration
class COIDCCredentialProvider;

// Field definitions for our credential provider
enum OIDC_FIELD_ID
{
    OIDCFI_TILEIMAGE = 0,
    OIDCFI_LABEL,
    OIDCFI_USERNAME,
    OIDCFI_PASSWORD,
    OIDCFI_SUBMIT,
    OIDCFI_FORGOT_PASSWORD,
    OIDCFI_NUM_FIELDS,
};

class COIDCCredential : public ICredentialProviderCredential2
{
public:
    // IUnknown
    STDMETHOD_(ULONG, AddRef)();
    STDMETHOD_(ULONG, Release)();
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);

    // ICredentialProviderCredential
    STDMETHOD(Advise)(ICredentialProviderCredentialEvents* pcpce);
    STDMETHOD(UnAdvise)();
    STDMETHOD(SetSelected)(BOOL* pbAutoLogon);
    STDMETHOD(SetDeselected)();
    STDMETHOD(GetFieldState)(DWORD dwFieldID, CREDENTIAL_PROVIDER_FIELD_STATE* pcpfs, CREDENTIAL_PROVIDER_FIELD_INTERACTIVE_STATE* pcpfis);
    STDMETHOD(GetStringValue)(DWORD dwFieldID, PWSTR* ppwsz);
    STDMETHOD(GetBitmapValue)(DWORD dwFieldID, HBITMAP* phbmp);
    STDMETHOD(GetCheckboxValue)(DWORD dwFieldID, BOOL* pbChecked, PWSTR* ppwszLabel);
    STDMETHOD(GetComboBoxValueCount)(DWORD dwFieldID, DWORD* pcItems, DWORD* pdwSelectedItem);
    STDMETHOD(GetComboBoxValueAt)(DWORD dwFieldID, DWORD dwItem, PWSTR* ppwsz);
    STDMETHOD(GetSubmitButtonValue)(DWORD dwFieldID, DWORD* pdwAdjacentTo);
    STDMETHOD(SetStringValue)(DWORD dwFieldID, PCWSTR pwz);
    STDMETHOD(SetCheckboxValue)(DWORD dwFieldID, BOOL bChecked);
    STDMETHOD(SetComboBoxSelectedValue)(DWORD dwFieldID, DWORD dwSelectedItem);
    STDMETHOD(CommandLinkClicked)(DWORD dwFieldID);
    STDMETHOD(GetSerialization)(CREDENTIAL_PROVIDER_GET_SERIALIZATION_RESPONSE* pcpgsr, CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs, PWSTR* ppwszOptionalStatusText, CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon);
    STDMETHOD(ReportResult)(NTSTATUS ntsStatus, NTSTATUS ntsSubstatus, PWSTR* ppwszOptionalStatusText, CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon);

    // ICredentialProviderCredential2
    STDMETHOD(GetUserSid)(PWSTR* ppszSid);

    // Constructor/Destructor
    COIDCCredential();
    virtual ~COIDCCredential();

    // Initialization
    HRESULT Initialize(
        CREDENTIAL_PROVIDER_USAGE_SCENARIO cpus,
        const CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* rgcpfd,
        DWORD cCpfd,
        COIDCCredentialProvider* pProvider);

private:
    // Helper methods
    HRESULT _AuthenticateWithAzureAD();
    HRESULT _ValidateTemporaryPassword();
    HRESULT _InitiateWHFBEnrollment();
    HRESULT _CreateLogonToken(PWSTR* ppwszUsername, PWSTR* ppwszDomain);
    HRESULT _GetUserProfilePath(PCWSTR pszUsername, PWSTR* ppwszProfilePath);
    HRESULT _SetupUserEnvironment();
    HRESULT _DisablePasswordProvider();
    HRESULT _ValidateNISTCompliance();
    HRESULT _LogSecurityEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType);
    
    // Hybrid OIDC authentication methods
    HRESULT _LaunchOIDCBrowserAuthentication(PCWSTR pwszUsername);
    HRESULT _WaitForOIDCToken(std::wstring& accessToken);
    HRESULT _ExchangeTokenForWindowsCredentials(const std::wstring& accessToken, PCWSTR pwszUsername);
    HRESULT _StartCallbackServer();
    void _StopCallbackServer();
    HRESULT _ExchangeCodeForToken(const std::wstring& authCode, std::wstring& accessToken);

    // Field management
    HRESULT _GetFieldString(DWORD dwFieldID, PWSTR* ppwsz);
    HRESULT _SetFieldString(DWORD dwFieldID, PCWSTR pwzValue);
    void _ClearFields();

    // Security helpers
    BOOL _IsComplexPassword(PCWSTR pszPassword);
    HRESULT _HashPassword(PCWSTR pszPassword, PWSTR* ppwszHash);
    HRESULT _SecureZeroPassword();

    // Member variables
    LONG m_cRef;                                                    // Reference count
    CREDENTIAL_PROVIDER_USAGE_SCENARIO m_cpus;                     // Usage scenario
    CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* m_rgFieldDescriptors;    // Field descriptors
    DWORD m_cFieldDescriptors;                                     // Number of field descriptors
    COIDCCredentialProvider* m_pProvider;                          // Parent provider
    ICredentialProviderCredentialEvents* m_pCredProvCredentialEvents; // Event interface

    // Field values
    PWSTR m_rgFieldStrings[OIDCFI_NUM_FIELDS];                       // Field string values
    
    // Authentication state
    std::wstring m_wstrUsername;                                   // Current username
    std::wstring m_wstrDomain;                                     // Current domain
    std::wstring m_wstrTempPassword;                               // Temporary password (cleared after use)
    std::wstring m_wstrUserSid;                                    // User SID
    HANDLE m_hUserToken;                                           // User token after successful auth
    std::wstring m_wstrAccessToken;                                // OIDC access token
    std::wstring m_authCode;                                       // OAuth authorization code
    bool m_authCancelled;                                          // Authentication cancelled flag
    
    // HTTP callback server
    SOCKET m_serverSocket;                                         // HTTP server socket
    BOOL m_serverRunning;                                          // Server running status
    
    // Security and compliance
    DWORD m_dwFailedAttempts;                                      // Failed authentication attempts
    FILETIME m_ftLastAttempt;                                      // Last authentication attempt
    BOOL m_bMFACompleted;                                          // MFA completion status
    BOOL m_bWHFBEnrollmentStarted;                                 // WHFB enrollment status
    
    // Thread safety
    CRITICAL_SECTION m_csCredential;                               // Critical section for thread safety
};


