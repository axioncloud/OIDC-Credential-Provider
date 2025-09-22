#pragma once
#include "framework.h"

class CWHFBManager
{
public:
    CWHFBManager();
    ~CWHFBManager();

    // WHFB enrollment methods
    HRESULT StartEnrollment(PCWSTR pszUsername, PCWSTR pszUserSid);
    HRESULT CheckEnrollmentStatus(PCWSTR pszUserSid, BOOL* pbEnrolled);
    HRESULT CompleteEnrollment(PCWSTR pszUserSid);
    HRESULT RevokeEnrollment(PCWSTR pszUserSid);

    // Certificate management
    HRESULT CreateUserCertificate(PCWSTR pszUserSid, PCWSTR pszCertTemplateName);
    HRESULT ValidateUserCertificate(PCWSTR pszUserSid);
    HRESULT RenewUserCertificate(PCWSTR pszUserSid);

    // Biometric enrollment
    HRESULT StartBiometricEnrollment(PCWSTR pszUserSid);
    HRESULT CheckBiometricCapability();
    HRESULT ValidateBiometricDevice();

    // PIN management
    HRESULT SetupPINComplexity();
    HRESULT ValidatePINPolicy(PCWSTR pszPIN);
    HRESULT ResetPIN(PCWSTR pszUserSid);

    // Policy enforcement
    HRESULT ApplyWHFBPolicy();
    HRESULT CheckComplianceRequirements();
    HRESULT ValidateTPMRequirements();

private:
    // Helper methods
    HRESULT _InitializeNGC();
    HRESULT _CreateKeyContainer(PCWSTR pszUserSid, NCRYPT_PROV_HANDLE* phProvider, NCRYPT_KEY_HANDLE* phKey);
    HRESULT _EnrollBiometric(PCWSTR pszUserSid);
    HRESULT _ConfigurePINPolicy();
    HRESULT _ValidateTPMVersion();
    HRESULT _RegisterWithAzureAD(PCWSTR pszUserSid, PCWSTR pszPublicKey);
    HRESULT _LogWHFBEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType);

    // Member variables
    NCRYPT_PROV_HANDLE m_hNGCProvider;
    BOOL m_bInitialized;
    std::wstring m_wstrTenantId;
    std::wstring m_wstrDeviceId;
};

// WHFB Constants
#define WHFB_PIN_MIN_LENGTH 6
#define WHFB_PIN_MAX_LENGTH 127
#define WHFB_CERT_TEMPLATE L"WHFBUserAuthentication"
#define NGC_ALGORITHM NCRYPT_RSA_ALGORITHM
#define NGC_KEY_LENGTH 2048
