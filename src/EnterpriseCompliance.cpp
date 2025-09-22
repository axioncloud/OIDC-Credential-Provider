#include "pch.h"
#include "EnterpriseCompliance.h"
#include "helpers.h"
#include <strsafe.h>
#include <sddl.h>
#include <wtsapi32.h>

CEnterpriseCompliance::CEnterpriseCompliance() :
    m_hAuditLogFile(INVALID_HANDLE_VALUE),
    m_hAlgorithm(nullptr),
    m_hKey(nullptr),
    m_bCryptoInitialized(FALSE),
    m_dwMaxLogSize(50 * 1024 * 1024), // 50MB
    m_dwLogRetentionDays(365), // 1 year retention
    m_dwSessionTimeoutMinutes(NIST_SESSION_TIMEOUT_MINUTES)
{
    InitializeCriticalSection(&m_csLogging);
    InitializeCriticalSection(&m_csSessions);
    
    // Use dynamic audit log path
    m_wstrAuditLogPath = GetAuditLogPath();
    
    _InitializeCryptography();
    InitializeAuditLogging();
}

CEnterpriseCompliance::~CEnterpriseCompliance()
{
    if (m_hAuditLogFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(m_hAuditLogFile);
    }
    
    if (m_hKey)
    {
        BCryptDestroyKey(m_hKey);
    }
    
    if (m_hAlgorithm)
    {
        BCryptCloseAlgorithmProvider(m_hAlgorithm, 0);
    }
    
    DeleteCriticalSection(&m_csLogging);
    DeleteCriticalSection(&m_csSessions);
}

HRESULT CEnterpriseCompliance::InitializeAuditLogging()
{
    HRESULT hr = S_OK;
    
    EnterCriticalSection(&m_csLogging);
    
    try
    {
        // Create audit log directory if it doesn't exist
        hr = _CreateAuditLogDirectory();
        
        if (SUCCEEDED(hr))
        {
            // Open audit log file
            SYSTEMTIME st;
            GetSystemTime(&st);
            
            WCHAR szLogFileName[MAX_PATH];
            StringCchPrintf(szLogFileName, ARRAYSIZE(szLogFileName),
                L"%saudit_%04d%02d%02d.log",
                m_wstrAuditLogPath.c_str(),
                st.wYear, st.wMonth, st.wDay);
            
            m_hAuditLogFile = CreateFile(szLogFileName,
                GENERIC_WRITE,
                FILE_SHARE_READ,
                nullptr,
                OPEN_ALWAYS,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                nullptr);
            
            if (m_hAuditLogFile != INVALID_HANDLE_VALUE)
            {
                // Move to end of file
                SetFilePointer(m_hAuditLogFile, 0, nullptr, FILE_END);
                
                // Write initialization entry
                LogEvent(L"AuditSystemInitialized", L"NIST 800-171 audit logging system initialized", NIST_EVENT_INFO);
            }
            else
            {
                hr = HRESULT_FROM_WIN32(GetLastError());
            }
        }
    }
    catch (...)
    {
        hr = E_FAIL;
    }
    
    LeaveCriticalSection(&m_csLogging);
    return hr;
}

HRESULT CEnterpriseCompliance::LogEvent(PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType)
{
    return LogSecurityEvent(L"SYSTEM", pszEvent, pszDetails, dwEventType);
}

HRESULT CEnterpriseCompliance::LogSecurityEvent(PCWSTR pszUsername, PCWSTR pszEvent, PCWSTR pszDetails, DWORD dwEventType)
{
    HRESULT hr = S_OK;
    
    if (!pszEvent || !pszDetails)
    {
        return E_INVALIDARG;
    }
    
    EnterCriticalSection(&m_csLogging);
    
    try
    {
        // Get current time
        SYSTEMTIME st;
        GetSystemTime(&st);
        
        // Determine event type string
        PCWSTR pszEventTypeStr = L"INFO";
        switch (dwEventType)
        {
        case NIST_EVENT_WARNING:
            pszEventTypeStr = L"WARNING";
            break;
        case NIST_EVENT_ERROR:
            pszEventTypeStr = L"ERROR";
            break;
        case NIST_EVENT_AUDIT:
            pszEventTypeStr = L"AUDIT";
            break;
        }
        
        // Get current process and thread IDs
        DWORD dwProcessId = GetCurrentProcessId();
        DWORD dwThreadId = GetCurrentThreadId();
        
        // Get session ID
        DWORD dwSessionId = 0;
        ProcessIdToSessionId(dwProcessId, &dwSessionId);
        
        // Build log entry
        WCHAR szLogEntry[2048];
        StringCchPrintf(szLogEntry, ARRAYSIZE(szLogEntry),
            L"%04d-%02d-%02d %02d:%02d:%02d.%03d UTC [%s] [PID:%lu] [TID:%lu] [SID:%lu] [USER:%s] %s: %s\r\n",
            st.wYear, st.wMonth, st.wDay,
            st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
            pszEventTypeStr,
            dwProcessId, dwThreadId, dwSessionId,
            pszUsername ? pszUsername : L"UNKNOWN",
            pszEvent, pszDetails);
        
        // Write to audit log
        hr = _WriteToAuditLog(szLogEntry);
        
        // Also write to Windows Event Log for critical events
        if (dwEventType == NIST_EVENT_ERROR || dwEventType == NIST_EVENT_AUDIT)
        {
            HANDLE hEventLog = RegisterEventSource(nullptr, L"OIDCCredentialProvider");
            if (hEventLog)
            {
                WORD wEventType = (dwEventType == NIST_EVENT_ERROR) ? EVENTLOG_ERROR_TYPE : EVENTLOG_AUDIT_SUCCESS;
                PCWSTR rgpwszStrings[] = { pszEvent, pszDetails, pszUsername ? pszUsername : L"SYSTEM" };
                
                ReportEvent(hEventLog, wEventType, 0, 0, nullptr, 3, 0, rgpwszStrings, nullptr);
                DeregisterEventSource(hEventLog);
            }
        }
    }
    catch (...)
    {
        hr = E_FAIL;
    }
    
    LeaveCriticalSection(&m_csLogging);
    return hr;
}

HRESULT CEnterpriseCompliance::TrackAuthenticationAttempts(PCWSTR pszUsername, BOOL bSuccessful)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername)
    {
        return E_INVALIDARG;
    }
    
    std::wstring wstrUsername = pszUsername;
    FILETIME ftNow;
    GetSystemTimeAsFileTime(&ftNow);
    
    if (bSuccessful)
    {
        // Reset failed attempts counter on successful authentication
        m_mapFailedAttempts[wstrUsername] = 0;
        LogSecurityEvent(pszUsername, L"AuthenticationSuccess", L"User authentication successful", NIST_EVENT_AUDIT);
    }
    else
    {
        // Increment failed attempts counter
        m_mapFailedAttempts[wstrUsername]++;
        m_mapLastAttempts[wstrUsername] = ftNow;
        
        WCHAR szDetails[256];
        StringCchPrintf(szDetails, ARRAYSIZE(szDetails), 
            L"Authentication failed. Attempt %lu of %lu",
            m_mapFailedAttempts[wstrUsername], NIST_MAX_LOGIN_ATTEMPTS);
        
        LogSecurityEvent(pszUsername, L"AuthenticationFailure", szDetails, NIST_EVENT_WARNING);
        
        // Check if user should be locked out
        if (m_mapFailedAttempts[wstrUsername] >= NIST_MAX_LOGIN_ATTEMPTS)
        {
            LogSecurityEvent(pszUsername, L"AccountLockout", L"Account locked due to excessive failed attempts", NIST_EVENT_ERROR);
        }
    }
    
    return hr;
}

HRESULT CEnterpriseCompliance::CheckAuthenticationLimits(PCWSTR pszUsername, BOOL* pbAllowed)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername || !pbAllowed)
    {
        return E_INVALIDARG;
    }
    
    *pbAllowed = TRUE;
    std::wstring wstrUsername = pszUsername;
    
    // Check failed attempts
    auto it = m_mapFailedAttempts.find(wstrUsername);
    if (it != m_mapFailedAttempts.end() && it->second >= NIST_MAX_LOGIN_ATTEMPTS)
    {
        // Check if lockout period has expired (15 minutes)
        auto itTime = m_mapLastAttempts.find(wstrUsername);
        if (itTime != m_mapLastAttempts.end())
        {
            FILETIME ftNow;
            GetSystemTimeAsFileTime(&ftNow);
            
            ULARGE_INTEGER uliNow, uliLast;
            uliNow.LowPart = ftNow.dwLowDateTime;
            uliNow.HighPart = ftNow.dwHighDateTime;
            uliLast.LowPart = itTime->second.dwLowDateTime;
            uliLast.HighPart = itTime->second.dwHighDateTime;
            
            // Check if 15 minutes have passed (in 100-nanosecond intervals)
            ULONGLONG ullLockoutDuration = 15ULL * 60 * 1000 * 1000 * 10; // 15 minutes
            
            if (uliNow.QuadPart - uliLast.QuadPart < ullLockoutDuration)
            {
                *pbAllowed = FALSE;
                LogSecurityEvent(pszUsername, L"AuthenticationBlocked", L"Authentication blocked due to lockout", NIST_EVENT_WARNING);
            }
            else
            {
                // Reset lockout
                m_mapFailedAttempts[wstrUsername] = 0;
                LogSecurityEvent(pszUsername, L"LockoutExpired", L"Account lockout period expired", NIST_EVENT_INFO);
            }
        }
        else
        {
            *pbAllowed = FALSE;
        }
    }
    
    return hr;
}

HRESULT CEnterpriseCompliance::CreateSecureSession(PCWSTR pszUsername, HANDLE* phSession)
{
    HRESULT hr = S_OK;
    
    if (!pszUsername || !phSession)
    {
        return E_INVALIDARG;
    }
    
    EnterCriticalSection(&m_csSessions);
    
    try
    {
        // Generate unique session handle
        HANDLE hSession = (HANDLE)((UINT_PTR)GetTickCount64() ^ (UINT_PTR)pszUsername);
        
        // Store session information
        FILETIME ftNow;
        GetSystemTimeAsFileTime(&ftNow);
        
        m_mapSessions[hSession] = std::make_pair(std::wstring(pszUsername), ftNow);
        
        *phSession = hSession;
        
        LogSecurityEvent(pszUsername, L"SessionCreated", L"Secure session created", NIST_EVENT_AUDIT);
    }
    catch (...)
    {
        hr = E_FAIL;
    }
    
    LeaveCriticalSection(&m_csSessions);
    return hr;
}

HRESULT CEnterpriseCompliance::ValidateSession(HANDLE hSession, BOOL* pbValid)
{
    HRESULT hr = S_OK;
    
    if (!pbValid)
    {
        return E_INVALIDARG;
    }
    
    *pbValid = FALSE;
    
    EnterCriticalSection(&m_csSessions);
    
    try
    {
        auto it = m_mapSessions.find(hSession);
        if (it != m_mapSessions.end())
        {
            // Check session timeout
            FILETIME ftNow;
            GetSystemTimeAsFileTime(&ftNow);
            
            ULARGE_INTEGER uliNow, uliSession;
            uliNow.LowPart = ftNow.dwLowDateTime;
            uliNow.HighPart = ftNow.dwHighDateTime;
            uliSession.LowPart = it->second.second.dwLowDateTime;
            uliSession.HighPart = it->second.second.dwHighDateTime;
            
            // Session timeout in 100-nanosecond intervals
            ULONGLONG ullTimeout = (ULONGLONG)m_dwSessionTimeoutMinutes * 60 * 1000 * 1000 * 10;
            
            if (uliNow.QuadPart - uliSession.QuadPart < ullTimeout)
            {
                *pbValid = TRUE;
                
                // Update session timestamp
                it->second.second = ftNow;
            }
            else
            {
                // Session expired
                LogSecurityEvent(it->second.first.c_str(), L"SessionExpired", L"Session expired due to timeout", NIST_EVENT_INFO);
                m_mapSessions.erase(it);
            }
        }
    }
    catch (...)
    {
        hr = E_FAIL;
    }
    
    LeaveCriticalSection(&m_csSessions);
    return hr;
}

HRESULT CEnterpriseCompliance::EncryptSensitiveData(PCBYTE pbData, DWORD cbData, PBYTE* ppbEncrypted, DWORD* pcbEncrypted)
{
    HRESULT hr = S_OK;
    
    if (!pbData || !cbData || !ppbEncrypted || !pcbEncrypted || !m_bCryptoInitialized)
    {
        return E_INVALIDARG;
    }
    
    NTSTATUS status = BCryptEncrypt(m_hKey, (PUCHAR)pbData, cbData, nullptr, nullptr, 0, nullptr, 0, pcbEncrypted, 0);
    
    if (NT_SUCCESS(status))
    {
        *ppbEncrypted = new(std::nothrow) BYTE[*pcbEncrypted];
        if (*ppbEncrypted)
        {
            status = BCryptEncrypt(m_hKey, (PUCHAR)pbData, cbData, nullptr, nullptr, 0, *ppbEncrypted, *pcbEncrypted, pcbEncrypted, 0);
            
            if (!NT_SUCCESS(status))
            {
                delete[] *ppbEncrypted;
                *ppbEncrypted = nullptr;
                hr = HRESULT_FROM_NT(status);
            }
        }
        else
        {
            hr = E_OUTOFMEMORY;
        }
    }
    else
    {
        hr = HRESULT_FROM_NT(status);
    }
    
    return hr;
}

HRESULT CEnterpriseCompliance::SecureEraseData(PVOID pData, SIZE_T cbData)
{
    if (!pData || !cbData)
    {
        return E_INVALIDARG;
    }
    
    // Use SecureZeroMemory for secure erasure
    SecureZeroMemory(pData, cbData);
    
    return S_OK;
}

// Private helper methods
HRESULT CEnterpriseCompliance::_CreateAuditLogDirectory()
{
    HRESULT hr = S_OK;
    
    if (!CreateDirectory(m_wstrAuditLogPath.c_str(), nullptr))
    {
        DWORD dwError = GetLastError();
        if (dwError != ERROR_ALREADY_EXISTS)
        {
            hr = HRESULT_FROM_WIN32(dwError);
        }
    }
    
    // Set appropriate permissions on the audit log directory
    if (SUCCEEDED(hr))
    {
        // Allow only SYSTEM and Administrators to access audit logs
        PSECURITY_DESCRIPTOR pSD = nullptr;
        
        if (ConvertStringSecurityDescriptorToSecurityDescriptor(
            L"D:(A;;GA;;;SY)(A;;GA;;;BA)", // SYSTEM and Administrators only
            SDDL_REVISION_1,
            &pSD,
            nullptr))
        {
            SetFileSecurity(m_wstrAuditLogPath.c_str(), DACL_SECURITY_INFORMATION, pSD);
            LocalFree(pSD);
        }
    }
    
    return hr;
}

HRESULT CEnterpriseCompliance::_WriteToAuditLog(PCWSTR pszLogEntry)
{
    HRESULT hr = S_OK;
    
    if (m_hAuditLogFile != INVALID_HANDLE_VALUE)
    {
        // Convert to UTF-8 for storage
        int cbUtf8 = WideCharToMultiByte(CP_UTF8, 0, pszLogEntry, -1, nullptr, 0, nullptr, nullptr);
        if (cbUtf8 > 0)
        {
            char* pszUtf8 = new(std::nothrow) char[cbUtf8];
            if (pszUtf8)
            {
                if (WideCharToMultiByte(CP_UTF8, 0, pszLogEntry, -1, pszUtf8, cbUtf8, nullptr, nullptr))
                {
                    DWORD dwBytesWritten;
                    if (!WriteFile(m_hAuditLogFile, pszUtf8, cbUtf8 - 1, &dwBytesWritten, nullptr))
                    {
                        hr = HRESULT_FROM_WIN32(GetLastError());
                    }
                    else
                    {
                        FlushFileBuffers(m_hAuditLogFile);
                    }
                }
                else
                {
                    hr = HRESULT_FROM_WIN32(GetLastError());
                }
                delete[] pszUtf8;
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
    }
    else
    {
        hr = E_HANDLE;
    }
    
    return hr;
}

HRESULT CEnterpriseCompliance::_InitializeCryptography()
{
    HRESULT hr = S_OK;
    
    // Open AES algorithm provider
    NTSTATUS status = BCryptOpenAlgorithmProvider(&m_hAlgorithm, BCRYPT_AES_ALGORITHM, nullptr, 0);
    
    if (NT_SUCCESS(status))
    {
        // Generate or load encryption key
        PBYTE pbKey = nullptr;
        DWORD cbKey = 0;
        
        hr = _GetMachineKey(&pbKey, &cbKey);
        
        if (SUCCEEDED(hr))
        {
            status = BCryptGenerateSymmetricKey(m_hAlgorithm, &m_hKey, nullptr, 0, pbKey, cbKey, 0);
            
            if (NT_SUCCESS(status))
            {
                m_bCryptoInitialized = TRUE;
            }
            else
            {
                hr = HRESULT_FROM_NT(status);
            }
            
            SecureZeroMemory(pbKey, cbKey);
            delete[] pbKey;
        }
    }
    else
    {
        hr = HRESULT_FROM_NT(status);
    }
    
    return hr;
}

HRESULT CEnterpriseCompliance::_GetMachineKey(PBYTE* ppbKey, DWORD* pcbKey)
{
    // Generate a machine-specific key based on hardware characteristics
    // This is a simplified implementation - in production, use proper key management
    
    HRESULT hr = S_OK;
    const DWORD cbKeySize = 32; // 256-bit key
    
    *ppbKey = new(std::nothrow) BYTE[cbKeySize];
    if (*ppbKey)
    {
        *pcbKey = cbKeySize;
        
        // Use BCryptGenRandom for cryptographically secure random key
        NTSTATUS status = BCryptGenRandom(nullptr, *ppbKey, cbKeySize, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        if (!NT_SUCCESS(status))
        {
            delete[] *ppbKey;
            *ppbKey = nullptr;
            hr = HRESULT_FROM_NT(status);
        }
    }
    else
    {
        hr = E_OUTOFMEMORY;
    }
    
    return hr;
}
