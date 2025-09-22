#include "pch.h"
#include <initguid.h>
#include "OIDCCredentialProvider.h"
#include "OIDCCredential.h"
#include "EventLogging.h"

// Define our CLSID
// {B5FD6F1D-129E-4BFF-9340-03606312F52B}
DEFINE_GUID(CLSID_OIDCCredentialProvider, 
    0xb5fd6f1d, 0x129e, 0x4bff, 0x93, 0x40, 0x3, 0x60, 0x63, 0x12, 0xf5, 0x2b);

// Global DLL reference count
static long g_cRef = 0;

// Class factory for OIDC Credential Provider
class COIDCCredentialProviderFactory : public IClassFactory
{
private:
    long m_cRef;

public:
    COIDCCredentialProviderFactory() : m_cRef(1) 
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"COIDCCredentialProviderFactory constructor called");
    }

    // IUnknown
    STDMETHOD_(ULONG, AddRef)()
    {
        return InterlockedIncrement(&m_cRef);
    }

    STDMETHOD_(ULONG, Release)()
    {
        long cRef = InterlockedDecrement(&m_cRef);
        if (cRef == 0)
        {
            delete this;
        }
        return cRef;
    }

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv)
    {
        if (riid == IID_IUnknown || riid == IID_IClassFactory)
        {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    // IClassFactory
    STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, void** ppv)
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"Class Factory CreateInstance called");
        
        *ppv = nullptr;
        
        if (pUnkOuter != nullptr)
        {
            WriteEventLog(EVENTLOG_WARNING_TYPE, L"CreateInstance: Aggregation not supported");
            return CLASS_E_NOAGGREGATION;
        }

        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"CreateInstance: Creating COIDCCredentialProvider");
        COIDCCredentialProvider* pProvider = new(std::nothrow) COIDCCredentialProvider();
        if (pProvider == nullptr)
        {
            WriteEventLog(EVENTLOG_ERROR_TYPE, L"CreateInstance: Failed to create COIDCCredentialProvider - out of memory");
            return E_OUTOFMEMORY;
        }

        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"CreateInstance: COIDCCredentialProvider created, calling QueryInterface");
        HRESULT hr = pProvider->QueryInterface(riid, ppv);
        pProvider->Release();
        
        if (SUCCEEDED(hr))
        {
            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"CreateInstance: QueryInterface succeeded, returning object");
        }
        else
        {
            WCHAR szError[256];
            swprintf_s(szError, L"CreateInstance: QueryInterface failed with HRESULT 0x%08X", hr);
            WriteEventLog(EVENTLOG_ERROR_TYPE, szError);
        }
        
        return hr;
    }

    STDMETHOD(LockServer)(BOOL fLock)
    {
        if (fLock)
        {
            DllAddRef();
        }
        else
        {
            DllRelease();
        }
        return S_OK;
    }
};

// Reference counting functions
void DllAddRef()
{
    InterlockedIncrement(&g_cRef);
}

void DllRelease()
{
    InterlockedDecrement(&g_cRef);
}

// DLL Entry Point
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"OIDC Credential Provider DLL loaded - DLL_PROCESS_ATTACH");
        break;
    case DLL_THREAD_ATTACH:
        break;
    case DLL_THREAD_DETACH:
        break;
    case DLL_PROCESS_DETACH:
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"OIDC Credential Provider DLL unloaded - DLL_PROCESS_DETACH");
        break;
    }
    return TRUE;
}

// DLL Export Functions
extern "C" {

// Used to determine whether the DLL can be unloaded by OLE
STDAPI DllCanUnloadNow(void)
{
    // Return S_OK if no objects are in use, S_FALSE otherwise
    return (g_cRef == 0) ? S_OK : S_FALSE;
}

// Returns a class factory to create an object of the requested type
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"DllGetClassObject called");
    
    *ppv = nullptr;
    
    if (IsEqualCLSID(rclsid, CLSID_OIDCCredentialProvider))
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"DllGetClassObject: CLSID matched, creating class factory");
        
        COIDCCredentialProviderFactory* pFactory = new(std::nothrow) COIDCCredentialProviderFactory();
        if (pFactory)
        {
            WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"DllGetClassObject: Class factory created successfully");
            HRESULT hr = pFactory->QueryInterface(riid, ppv);
            pFactory->Release();
            
            if (SUCCEEDED(hr))
            {
                WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"DllGetClassObject: QueryInterface succeeded");
            }
            else
            {
                WCHAR szError[256];
                swprintf_s(szError, L"DllGetClassObject: QueryInterface failed with HRESULT 0x%08X", hr);
                WriteEventLog(EVENTLOG_ERROR_TYPE, szError);
            }
            
            return hr;
        }
        else
        {
            WriteEventLog(EVENTLOG_ERROR_TYPE, L"DllGetClassObject: Failed to create class factory - out of memory");
        }
        return E_OUTOFMEMORY;
    }
    else
    {
        WriteEventLog(EVENTLOG_WARNING_TYPE, L"DllGetClassObject: CLSID not recognized");
    }
    
    return CLASS_E_CLASSNOTAVAILABLE;
}

// DllRegisterServer - Adds entries to the system registry
STDAPI DllRegisterServer(void)
{
    WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"DllRegisterServer called");
    
    HRESULT hr = S_OK;
    
    // Get the module file name
    WCHAR szModule[MAX_PATH];
    if (GetModuleFileNameW(GetModuleHandle(L"OIDCCredentialProvider.dll"), szModule, ARRAYSIZE(szModule)) == 0)
    {
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"DllRegisterServer: Failed to get module file name");
        return HRESULT_FROM_WIN32(GetLastError());
    }
    
    // Register the CLSID
    HKEY hKey = nullptr;
    DWORD dwDisposition;
    
    // Create/Open the CLSID registry key
    LONG lResult = RegCreateKeyExW(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Classes\\CLSID\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}",
        0,
        nullptr,
        REG_OPTION_NON_VOLATILE,
        KEY_WRITE,
        nullptr,
        &hKey,
        &dwDisposition);
    
    if (lResult == ERROR_SUCCESS)
    {
        // Set the provider name
        LPCWSTR pszProviderName = L"OIDC Credential Provider";
        lResult = RegSetValueExW(hKey, nullptr, 0, REG_SZ, 
                                (LPBYTE)pszProviderName, 
                                (DWORD)(wcslen(pszProviderName) + 1) * sizeof(WCHAR));
        
        RegCloseKey(hKey);
    }
    
    if (lResult == ERROR_SUCCESS)
    {
        // Create/Open the InprocServer32 registry key
        lResult = RegCreateKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Classes\\CLSID\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}\\InprocServer32",
            0,
            nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_WRITE,
            nullptr,
            &hKey,
            &dwDisposition);
        
        if (lResult == ERROR_SUCCESS)
        {
            // Set the DLL path
            lResult = RegSetValueExW(hKey, nullptr, 0, REG_SZ, 
                                    (LPBYTE)szModule, 
                                    (DWORD)(wcslen(szModule) + 1) * sizeof(WCHAR));
            
            if (lResult == ERROR_SUCCESS)
            {
                // Set the threading model
                LPCWSTR pszThreadingModel = L"Apartment";
                lResult = RegSetValueExW(hKey, L"ThreadingModel", 0, REG_SZ, 
                                        (LPBYTE)pszThreadingModel, 
                                        (DWORD)(wcslen(pszThreadingModel) + 1) * sizeof(WCHAR));
            }
            
            RegCloseKey(hKey);
        }
    }
    
    // Register the credential provider
    if (lResult == ERROR_SUCCESS)
    {
        // Create/Open the credential provider registry key
        lResult = RegCreateKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\Credential Providers\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}",
            0,
            nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_WRITE,
            nullptr,
            &hKey,
            &dwDisposition);
        
        if (lResult == ERROR_SUCCESS)
        {
            // Set the provider name
            LPCWSTR pszProviderName = L"OIDC Credential Provider";
            lResult = RegSetValueExW(hKey, nullptr, 0, REG_SZ, 
                                    (LPBYTE)pszProviderName, 
                                    (DWORD)(wcslen(pszProviderName) + 1) * sizeof(WCHAR));
            
            RegCloseKey(hKey);
        }
    }
    
    if (lResult != ERROR_SUCCESS)
    {
        hr = HRESULT_FROM_WIN32(lResult);
        WriteEventLog(EVENTLOG_ERROR_TYPE, L"DllRegisterServer: Failed to register credential provider");
    }
    else
    {
        WriteEventLog(EVENTLOG_INFORMATION_TYPE, L"DllRegisterServer: Successfully registered OIDC Credential Provider");
    }
    
    return hr;
}

// DllUnregisterServer - Removes entries from the system registry
STDAPI DllUnregisterServer(void)
{
    HRESULT hr = S_OK;
    
    // Remove the credential provider registry key
    LONG lResult = RegDeleteTreeW(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\Credential Providers\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}");
    
    if (lResult != ERROR_SUCCESS && lResult != ERROR_FILE_NOT_FOUND)
    {
        hr = HRESULT_FROM_WIN32(lResult);
    }
    
    // Remove the CLSID registry key
    lResult = RegDeleteTreeW(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Classes\\CLSID\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}");
    
    if (lResult != ERROR_SUCCESS && lResult != ERROR_FILE_NOT_FOUND)
    {
        hr = HRESULT_FROM_WIN32(lResult);
    }
    
    return hr;
}

} // extern "C"