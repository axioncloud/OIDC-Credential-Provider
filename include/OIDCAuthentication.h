#pragma once
#include "framework.h"

class COIDCAuthentication
{
public:
    COIDCAuthentication();
    ~COIDCAuthentication();

    // Initialization
    HRESULT Initialize(PCWSTR pszTenantId, PCWSTR pszClientId, PCWSTR pszClientSecret);

    // Authentication methods
    HRESULT AuthenticateUser(PCWSTR pszUsername, PCWSTR pszPassword, BOOL* pbMFACompleted);
    HRESULT ValidateAccessToken(PCWSTR pszAccessToken);
    HRESULT RefreshAccessToken(PCWSTR pszRefreshToken, PWSTR* ppszNewAccessToken);

    // MFA methods
    HRESULT InitiateMFA(PCWSTR pszUsername, PCWSTR pszAccessToken);
    HRESULT CompleteMFA(PCWSTR pszMFACode, PCWSTR pszAccessToken);
    HRESULT GetMFAMethods(PCWSTR pszAccessToken, std::vector<std::wstring>& methods);

    // User information
    HRESULT GetUserInfo(PCWSTR pszAccessToken, PWSTR* ppszUserJson);
    HRESULT GetUserSid(PCWSTR pszUsername, std::wstring* pwstrUserSid);
    HRESULT GetUserGroups(PCWSTR pszAccessToken, std::vector<std::wstring>& groups);

    // Device registration
    HRESULT RegisterDevice(PCWSTR pszDeviceName, PCWSTR pszPublicKey, PWSTR* ppszDeviceId);
    HRESULT UpdateDeviceKey(PCWSTR pszDeviceId, PCWSTR pszNewPublicKey);
    HRESULT DeregisterDevice(PCWSTR pszDeviceId);

    // Conditional access
    HRESULT EvaluateConditionalAccess(PCWSTR pszAccessToken, BOOL* pbCompliant);
    HRESULT GetComplianceDetails(PCWSTR pszAccessToken, PWSTR* ppszComplianceJson);

    // Token management
    HRESULT GetDeviceToken(PCWSTR pszDeviceId, PWSTR* ppszDeviceToken);
    HRESULT ValidateDeviceCompliance(PCWSTR pszDeviceToken);

    // WebView2 Interactive Authentication
    HRESULT AuthenticateInteractive(HWND hwndParent, PWSTR* ppszAccessToken, PWSTR* ppszRefreshToken);
    HRESULT AuthenticateWithMFA(HWND hwndParent, PCWSTR pszUsername, PWSTR* ppszAccessToken);

private:
    // HTTP helper methods
    HRESULT _MakeHTTPRequest(PCWSTR pszUrl, PCWSTR pszMethod, PCWSTR pszHeaders, PCWSTR pszData, PWSTR* ppszResponse);
    HRESULT _ParseJSONResponse(PCWSTR pszJson, PCWSTR pszKey, std::wstring& value);
    HRESULT _BuildAuthenticationURL(PCWSTR pszUsername, std::wstring& url);
    HRESULT _BuildHeaders(PCWSTR pszAccessToken, std::wstring& headers);

    // Token validation
    HRESULT _ValidateJWT(PCWSTR pszToken, BOOL* pbValid);
    HRESULT _DecodeJWTPayload(PCWSTR pszToken, PWSTR* ppszPayload);
    HRESULT _VerifyJWTSignature(PCWSTR pszToken, PCWSTR pszPublicKey);

    // Encryption helpers
    HRESULT _EncryptClientSecret(PCWSTR pszSecret, std::wstring& encryptedSecret);
    HRESULT _DecryptClientSecret(PCWSTR pszEncryptedSecret, std::wstring& secret);
    HRESULT _GenerateNonce(std::wstring& nonce);

    // Error handling
    HRESULT _ParseAzureADError(PCWSTR pszErrorResponse, PWSTR* ppszErrorMessage);
    HRESULT _LogAuthenticationEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType);

    // WebView2 helpers
    HRESULT _BuildInteractiveAuthURL(std::wstring& authUrl);
    HRESULT _ExchangeCodeForTokens(PCWSTR pszAuthCode, PWSTR* ppszAccessToken, PWSTR* ppszRefreshToken);

    // Member variables
    std::wstring m_wstrTenantId;
    std::wstring m_wstrClientId;
    std::wstring m_wstrClientSecret;
    std::wstring m_wstrAuthorityUrl;
    std::wstring m_wstrGraphUrl;
    
    HINTERNET m_hSession;
    BOOL m_bInitialized;
    
    // Security
    CRITICAL_SECTION m_csAuth;
    std::map<std::wstring, FILETIME> m_mapTokenCache;
    
    // Compliance tracking
    DWORD m_dwFailedAuthAttempts;
    FILETIME m_ftLastAuthAttempt;
};

// Azure AD Constants
#define AZURE_AD_AUTHORITY_URL L"https://login.microsoftonline.com/"
#define AZURE_AD_GRAPH_URL L"https://graph.microsoft.com/"
#define AZURE_AD_TOKEN_ENDPOINT L"/oauth2/v2.0/token"
#define AZURE_AD_USER_ENDPOINT L"/v1.0/me"
#define AZURE_AD_DEVICE_ENDPOINT L"/v1.0/devices"
#define AZURE_AD_MFA_ENDPOINT L"/v1.0/me/authentication/methods"

// Scopes
#define AZURE_AD_SCOPE_USERREAD L"https://graph.microsoft.com/User.Read"
#define AZURE_AD_SCOPE_DEVICEREAD L"https://graph.microsoft.com/Device.Read"
#define AZURE_AD_SCOPE_DIRECTORYREAD L"https://graph.microsoft.com/Directory.Read.All"
