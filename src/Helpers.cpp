#include "pch.h"
#include "OIDCCredentialProvider.h"
#include "OIDCCredential.h"
#include "helpers.h"
#include <comdef.h>
#include <shlwapi.h>

// Helper function to get dynamic audit log path
std::wstring GetAuditLogPath()
{
    WCHAR szWindowsDir[MAX_PATH];
    GetWindowsDirectoryW(szWindowsDir, MAX_PATH);
    
    std::wstring auditLogPath = szWindowsDir;
    auditLogPath += NIST_AUDIT_LOG_SUBPATH;
    
    return auditLogPath;
}

// Helper function to get dynamic temp log path for debug logs
std::wstring GetTempLogPath()
{
    WCHAR szTempDir[MAX_PATH];
    GetTempPathW(MAX_PATH, szTempDir);
    
    std::wstring tempLogPath = szTempDir;
    tempLogPath += L"oidc_debug.log";
    
    return tempLogPath;
}

// Helper function to get a string from registry
HRESULT GetStringRegKey(HKEY hKey, const std::wstring& strValueName, std::wstring& strValue)
{
    WCHAR szBuffer[512];
    DWORD dwBufferSize = sizeof(szBuffer);
    ULONG nError = RegQueryValueExW(hKey, strValueName.c_str(), 0, NULL, (LPBYTE)szBuffer, &dwBufferSize);
    
    if (ERROR_SUCCESS == nError)
    {
        strValue = szBuffer;
        return S_OK;
    }
    
    return HRESULT_FROM_WIN32(nError);
}

// Helper function to set a string in registry
HRESULT SetStringRegKey(HKEY hKey, const std::wstring& strValueName, const std::wstring& strValue)
{
    ULONG nError = RegSetValueExW(hKey, strValueName.c_str(), 0, REG_SZ, 
                                  (LPBYTE)strValue.c_str(), 
                                  (DWORD)(strValue.length() + 1) * sizeof(WCHAR));
    
    return HRESULT_FROM_WIN32(nError);
}

// Helper function to create a GUID string
std::wstring CreateGuidString()
{
    GUID guid;
    CoCreateGuid(&guid);
    
    OLECHAR* guidString;
    StringFromCLSID(guid, &guidString);
    
    std::wstring result(guidString);
    CoTaskMemFree(guidString);
    
    return result;
}

// Note: SHStrDupW is provided by shlwapi.lib, no custom implementation needed

// Helper function to copy field descriptors
HRESULT FieldDescriptorCopy(const CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR& rcpfd, CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* pcpfd)
{
    HRESULT hr;
    CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR cpfd = {};

    cpfd.dwFieldID = rcpfd.dwFieldID;
    cpfd.cpft = rcpfd.cpft;
    cpfd.pszLabel = nullptr;
    cpfd.guidFieldType = rcpfd.guidFieldType;

    if (rcpfd.pszLabel)
    {
        hr = SHStrDupW(rcpfd.pszLabel, &cpfd.pszLabel);
        if (FAILED(hr))
        {
            return hr;
        }
    }

    *pcpfd = cpfd;
    return S_OK;
}