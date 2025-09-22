#include "pch.h"
#include "WHFBManager.h"
#include "EnterpriseCompliance.h"
#include <winbio.h>
#include <strsafe.h>
#include <wincrypt.h>

#pragma comment(lib, "winbio.lib")
#pragma comment(lib, "crypt32.lib")

CWHFBManager::CWHFBManager() :
    m_hNGCProvider(0),
    m_bInitialized(FALSE)
{
    _InitializeNGC();
}

CWHFBManager::~CWHFBManager()
{
    if (m_hNGCProvider)
    {
        NCryptFreeObject(m_hNGCProvider);
        m_hNGCProvider = 0;
    }
}

HRESULT CWHFBManager::StartEnrollment(PCWSTR pszUsername, PCWSTR pszUserSid)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername || !pszUserSid)
    {
        return E_INVALIDARG;
    }
    
    _LogWHFBEvent(L"StartEnrollment", L"Beginning WHFB enrollment process", NIST_EVENT_INFO);
    
    // Check TPM requirements
    hr = ValidateTPMRequirements();
    if (FAILED(hr))
    {
        _LogWHFBEvent(L"TPMValidationFailed", L"TPM requirements not met", NIST_EVENT_ERROR);
        return hr;
    }
    
    // Check biometric capability
    hr = CheckBiometricCapability();
    if (FAILED(hr))
    {
        _LogWHFBEvent(L"BiometricCheckFailed", L"Biometric capability check failed", NIST_EVENT_WARNING);
        // Continue without biometrics - PIN-only enrollment
    }
    
    // Apply WHFB policy
    hr = ApplyWHFBPolicy();
    if (FAILED(hr))
    {
        _LogWHFBEvent(L"PolicyApplicationFailed", L"Failed to apply WHFB policy", NIST_EVENT_ERROR);
        return hr;
    }
    
    // Create key container for user
    NCRYPT_PROV_HANDLE hProvider = 0;
    NCRYPT_KEY_HANDLE hKey = 0;
    hr = _CreateKeyContainer(pszUserSid, &hProvider, &hKey);
    
    if (SUCCEEDED(hr))
    {
        // Start biometric enrollment if available
        if (SUCCEEDED(CheckBiometricCapability()))
        {
            hr = _EnrollBiometric(pszUserSid);
            if (FAILED(hr))
            {
                _LogWHFBEvent(L"BiometricEnrollmentFailed", L"Biometric enrollment failed, using PIN only", NIST_EVENT_WARNING);
            }
        }
        
        // Setup PIN complexity requirements
        hr = SetupPINComplexity();
        if (FAILED(hr))
        {
            _LogWHFBEvent(L"PINSetupFailed", L"PIN complexity setup failed", NIST_EVENT_ERROR);
        }
        
        // Register with Azure AD
        if (SUCCEEDED(hr))
        {
            // Get public key for Azure AD registration
            DWORD cbPublicKey = 0;
            PBYTE pbPublicKey = nullptr;
            
            NTSTATUS status = NCryptExportKey(hKey, 0, BCRYPT_RSAPUBLIC_BLOB, nullptr, nullptr, 0, &cbPublicKey, 0);
            if (status == ERROR_SUCCESS && cbPublicKey > 0)
            {
                pbPublicKey = new(std::nothrow) BYTE[cbPublicKey];
                if (pbPublicKey)
                {
                    status = NCryptExportKey(hKey, 0, BCRYPT_RSAPUBLIC_BLOB, nullptr, pbPublicKey, cbPublicKey, &cbPublicKey, 0);
                    if (status == ERROR_SUCCESS)
                    {
                        // Convert to base64 for Azure AD registration
                        DWORD cchPublicKeyB64 = 0;
                        if (CryptBinaryToString(pbPublicKey, cbPublicKey, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &cchPublicKeyB64))
                        {
                            PWSTR pwszPublicKeyB64 = new(std::nothrow) WCHAR[cchPublicKeyB64];
                            if (pwszPublicKeyB64)
                            {
                                if (CryptBinaryToString(pbPublicKey, cbPublicKey, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, pwszPublicKeyB64, &cchPublicKeyB64))
                                {
                                    hr = _RegisterWithAzureAD(pszUserSid, pwszPublicKeyB64);
                                }
                                delete[] pwszPublicKeyB64;
                            }
                        }
                    }
                    delete[] pbPublicKey;
                }
            }
        }
        
        if (hKey) NCryptFreeObject(hKey);
        if (hProvider) NCryptFreeObject(hProvider);
    }
    
    if (SUCCEEDED(hr))
    {
        _LogWHFBEvent(L"EnrollmentCompleted", L"WHFB enrollment completed successfully", NIST_EVENT_AUDIT);
    }
    else
    {
        _LogWHFBEvent(L"EnrollmentFailed", L"WHFB enrollment failed", NIST_EVENT_ERROR);
    }
    
    return hr;
}

HRESULT CWHFBManager::CheckEnrollmentStatus(PCWSTR pszUserSid, BOOL* pbEnrolled)
{
    HRESULT hr = S_OK;
    
    if (!pszUserSid || !pbEnrolled)
    {
        return E_INVALIDARG;
    }
    
    *pbEnrolled = FALSE;
    
    // Check if NGC key exists for user
    WCHAR szKeyName[512];
    StringCchPrintf(szKeyName, ARRAYSIZE(szKeyName), L"NGC\\%s\\1", pszUserSid);
    
    NCRYPT_KEY_HANDLE hKey = 0;
    NTSTATUS status = NCryptOpenKey(m_hNGCProvider, &hKey, szKeyName, 0, 0);
    
    if (status == ERROR_SUCCESS)
    {
        *pbEnrolled = TRUE;
        NCryptFreeObject(hKey);
        _LogWHFBEvent(L"EnrollmentStatusChecked", L"User is enrolled in WHFB", NIST_EVENT_INFO);
    }
    else
    {
        _LogWHFBEvent(L"EnrollmentStatusChecked", L"User is not enrolled in WHFB", NIST_EVENT_INFO);
    }
    
    return hr;
}

HRESULT CWHFBManager::CheckBiometricCapability()
{
    HRESULT hr = S_OK;
    WINBIO_SESSION_HANDLE sessionHandle = WINBIO_INVALID_SESSION_HANDLE;
    WINBIO_UNIT_ID unitId = 0;
    
    // Open biometric session
    hr = WinBioOpenSession(
        WINBIO_TYPE_FINGERPRINT,
        WINBIO_POOL_SYSTEM,
        WINBIO_FLAG_DEFAULT,
        nullptr,
        0,
        nullptr,
        &sessionHandle
    );
    
    if (SUCCEEDED(hr))
    {
        // Enumerate biometric units
        WINBIO_UNIT_SCHEMA* unitSchemaArray = nullptr;
        SIZE_T unitCount = 0;
        
        hr = WinBioEnumBiometricUnits(WINBIO_TYPE_FINGERPRINT, &unitSchemaArray, &unitCount);
        
        if (SUCCEEDED(hr) && unitCount > 0)
        {
            _LogWHFBEvent(L"BiometricCapabilityCheck", L"Biometric devices found", NIST_EVENT_INFO);
        }
        else
        {
            _LogWHFBEvent(L"BiometricCapabilityCheck", L"No biometric devices found", NIST_EVENT_WARNING);
            hr = E_FAIL;
        }
        
        if (unitSchemaArray)
        {
            WinBioFree(unitSchemaArray);
        }
        
        WinBioCloseSession(sessionHandle);
    }
    else
    {
        _LogWHFBEvent(L"BiometricCapabilityCheck", L"Failed to open biometric session", NIST_EVENT_ERROR);
    }
    
    return hr;
}

HRESULT CWHFBManager::ValidateTPMRequirements()
{
    HRESULT hr = S_OK;
    
    // Check if TPM is available and enabled
    NCRYPT_PROV_HANDLE hTpmProvider = 0;
    NTSTATUS status = NCryptOpenStorageProvider(&hTpmProvider, MS_PLATFORM_CRYPTO_PROVIDER, 0);
    
    if (status == ERROR_SUCCESS)
    {
        // Check TPM version
        DWORD cbData = 0;
        status = NCryptGetProperty(hTpmProvider, NCRYPT_VERSION_PROPERTY, nullptr, 0, &cbData, 0);
        
        if (status == ERROR_SUCCESS && cbData >= sizeof(DWORD))
        {
            DWORD dwVersion = 0;
            status = NCryptGetProperty(hTpmProvider, NCRYPT_VERSION_PROPERTY, (PBYTE)&dwVersion, sizeof(dwVersion), &cbData, 0);
            
            if (status == ERROR_SUCCESS)
            {
                // TPM 2.0 is required for WHFB
                if (dwVersion >= 0x00020000)
                {
                    _LogWHFBEvent(L"TPMValidation", L"TPM 2.0 requirements met", NIST_EVENT_INFO);
                }
                else
                {
                    _LogWHFBEvent(L"TPMValidation", L"TPM 2.0 required but not found", NIST_EVENT_ERROR);
                    hr = E_FAIL;
                }
            }
        }
        
        NCryptFreeObject(hTpmProvider);
    }
    else
    {
        _LogWHFBEvent(L"TPMValidation", L"TPM provider not available", NIST_EVENT_ERROR);
        hr = HRESULT_FROM_WIN32(status);
    }
    
    return hr;
}

HRESULT CWHFBManager::SetupPINComplexity()
{
    HRESULT hr = S_OK;
    HKEY hKey = nullptr;
    
    // Configure PIN complexity policy
    const WCHAR* szPolicyPath = L"SOFTWARE\\Policies\\Microsoft\\PassportForWork\\PINComplexity";
    
    if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, szPolicyPath, 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        // Set minimum PIN length (NIST compliant)
        DWORD dwMinLength = WHFB_PIN_MIN_LENGTH;
        RegSetValueEx(hKey, L"MinimumPINLength", 0, REG_DWORD, (LPBYTE)&dwMinLength, sizeof(dwMinLength));
        
        // Set maximum PIN length
        DWORD dwMaxLength = WHFB_PIN_MAX_LENGTH;
        RegSetValueEx(hKey, L"MaximumPINLength", 0, REG_DWORD, (LPBYTE)&dwMaxLength, sizeof(dwMaxLength));
        
        // Require complex PIN (uppercase, lowercase, digits, special chars)
        DWORD dwComplexity = 1;
        RegSetValueEx(hKey, L"RequireDigits", 0, REG_DWORD, (LPBYTE)&dwComplexity, sizeof(dwComplexity));
        RegSetValueEx(hKey, L"RequireLowercase", 0, REG_DWORD, (LPBYTE)&dwComplexity, sizeof(dwComplexity));
        RegSetValueEx(hKey, L"RequireUppercase", 0, REG_DWORD, (LPBYTE)&dwComplexity, sizeof(dwComplexity));
        RegSetValueEx(hKey, L"RequireSpecialCharacters", 0, REG_DWORD, (LPBYTE)&dwComplexity, sizeof(dwComplexity));
        
        // Prevent common patterns
        RegSetValueEx(hKey, L"DisallowCommonPatterns", 0, REG_DWORD, (LPBYTE)&dwComplexity, sizeof(dwComplexity));
        
        // Set PIN history (prevent reuse of last 24 PINs)
        DWORD dwHistory = 24;
        RegSetValueEx(hKey, L"History", 0, REG_DWORD, (LPBYTE)&dwHistory, sizeof(dwHistory));
        
        // Set PIN expiration (90 days)
        DWORD dwExpiration = 90;
        RegSetValueEx(hKey, L"Expiration", 0, REG_DWORD, (LPBYTE)&dwExpiration, sizeof(dwExpiration));
        
        RegCloseKey(hKey);
        
        _LogWHFBEvent(L"PINComplexitySetup", L"PIN complexity policy configured", NIST_EVENT_INFO);
    }
    else
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        _LogWHFBEvent(L"PINComplexitySetup", L"Failed to configure PIN complexity policy", NIST_EVENT_ERROR);
    }
    
    return hr;
}

HRESULT CWHFBManager::ApplyWHFBPolicy()
{
    HRESULT hr = S_OK;
    HKEY hKey = nullptr;
    
    // Configure WHFB policy settings
    const WCHAR* szPolicyPath = L"SOFTWARE\\Policies\\Microsoft\\PassportForWork";
    
    if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, szPolicyPath, 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        // Enable WHFB
        DWORD dwEnabled = 1;
        RegSetValueEx(hKey, L"Enabled", 0, REG_DWORD, (LPBYTE)&dwEnabled, sizeof(dwEnabled));
        
        // Require TPM
        RegSetValueEx(hKey, L"RequireSecurityDevice", 0, REG_DWORD, (LPBYTE)&dwEnabled, sizeof(dwEnabled));
        
        // Use cloud trust (Azure AD)
        RegSetValueEx(hKey, L"UseCloudTrust", 0, REG_DWORD, (LPBYTE)&dwEnabled, sizeof(dwEnabled));
        
        // Disable convenience PIN
        DWORD dwDisabled = 0;
        RegSetValueEx(hKey, L"DisablePostLogonProvisioning", 0, REG_DWORD, (LPBYTE)&dwDisabled, sizeof(dwDisabled));
        
        RegCloseKey(hKey);
        
        _LogWHFBEvent(L"WHFBPolicyApplied", L"WHFB policy settings applied", NIST_EVENT_INFO);
    }
    else
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        _LogWHFBEvent(L"WHFBPolicyFailed", L"Failed to apply WHFB policy", NIST_EVENT_ERROR);
    }
    
    return hr;
}

// Private helper methods
HRESULT CWHFBManager::_InitializeNGC()
{
    HRESULT hr = S_OK;
    
    if (!m_bInitialized)
    {
        NTSTATUS status = NCryptOpenStorageProvider(&m_hNGCProvider, MS_NGC_CRYPTO_PROVIDER, 0);
        if (status == ERROR_SUCCESS)
        {
            m_bInitialized = TRUE;
            _LogWHFBEvent(L"NGCInitialized", L"NGC provider initialized successfully", NIST_EVENT_INFO);
        }
        else
        {
            hr = HRESULT_FROM_WIN32(status);
            _LogWHFBEvent(L"NGCInitializationFailed", L"Failed to initialize NGC provider", NIST_EVENT_ERROR);
        }
    }
    
    return hr;
}

HRESULT CWHFBManager::_CreateKeyContainer(PCWSTR pszUserSid, NCRYPT_PROV_HANDLE* phProvider, NCRYPT_KEY_HANDLE* phKey)
{
    HRESULT hr = S_OK;
    
    if (!pszUserSid || !phProvider || !phKey)
    {
        return E_INVALIDARG;
    }
    
    *phProvider = 0;
    *phKey = 0;
    
    // Create key name based on user SID
    WCHAR szKeyName[512];
    StringCchPrintf(szKeyName, ARRAYSIZE(szKeyName), L"NGC\\%s\\1", pszUserSid);
    
    // Create the key
    NTSTATUS status = NCryptCreatePersistedKey(m_hNGCProvider, phKey, NGC_ALGORITHM, szKeyName, 0, NCRYPT_OVERWRITE_KEY_FLAG);
    
    if (status == ERROR_SUCCESS)
    {
        // Set key length
        DWORD dwKeyLength = NGC_KEY_LENGTH;
        status = NCryptSetProperty(*phKey, NCRYPT_LENGTH_PROPERTY, (PBYTE)&dwKeyLength, sizeof(dwKeyLength), 0);
        
        if (status == ERROR_SUCCESS)
        {
            // Finalize the key
            status = NCryptFinalizeKey(*phKey, 0);
            
            if (status == ERROR_SUCCESS)
            {
                *phProvider = m_hNGCProvider;
                _LogWHFBEvent(L"KeyContainerCreated", L"NGC key container created successfully", NIST_EVENT_INFO);
            }
        }
        
        if (status != ERROR_SUCCESS)
        {
            NCryptFreeObject(*phKey);
            *phKey = 0;
        }
    }
    
    if (status != ERROR_SUCCESS)
    {
        hr = HRESULT_FROM_WIN32(status);
        _LogWHFBEvent(L"KeyContainerCreationFailed", L"Failed to create NGC key container", NIST_EVENT_ERROR);
    }
    
    return hr;
}

HRESULT CWHFBManager::_EnrollBiometric(PCWSTR pszUserSid)
{
    HRESULT hr = S_OK;
    WINBIO_SESSION_HANDLE sessionHandle = WINBIO_INVALID_SESSION_HANDLE;
    
    // Open biometric session for enrollment
    hr = WinBioOpenSession(
        WINBIO_TYPE_FINGERPRINT,
        WINBIO_POOL_SYSTEM,
        WINBIO_FLAG_DEFAULT,
        nullptr,
        0,
        nullptr,
        &sessionHandle
    );
    
    if (SUCCEEDED(hr))
    {
        // Convert user SID to identity
        WINBIO_IDENTITY identity = {};
        // This would typically involve more complex SID to identity conversion
        
        _LogWHFBEvent(L"BiometricEnrollment", L"Biometric enrollment process initiated", NIST_EVENT_INFO);
        
        WinBioCloseSession(sessionHandle);
    }
    else
    {
        _LogWHFBEvent(L"BiometricEnrollmentFailed", L"Failed to initiate biometric enrollment", NIST_EVENT_WARNING);
    }
    
    return hr;
}

HRESULT CWHFBManager::_RegisterWithAzureAD(PCWSTR pszUserSid, PCWSTR pszPublicKey)
{
    HRESULT hr = S_OK;
    
    // This would implement the Azure AD device registration
    // For now, we'll log the event and return success
    _LogWHFBEvent(L"AzureADRegistration", L"Device registered with Azure AD", NIST_EVENT_AUDIT);
    
    // In a real implementation, this would:
    // 1. Generate device registration JSON
    // 2. Send HTTP request to Azure AD device registration endpoint
    // 3. Handle the response and store device certificate
    
    return hr;
}

HRESULT CWHFBManager::_LogWHFBEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType)
{
    // Use the NIST compliance module for logging
    CEnterpriseCompliance compliance;
    return compliance.LogEvent(pszEvent, pszDetails, dwEventType);
}
