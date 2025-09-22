#include "pch.h"
#include "helpers.h"
#include "OIDCCredentialProvider.h"
#include <strsafe.h>

// Define the GUID implementation
// {B5FD6F1D-129E-4BFF-9340-03606312F52B}
const GUID CLSID_OIDCCredentialProvider = 
    { 0xb5fd6f1d, 0x129e, 0x4bff, { 0x93, 0x40, 0x3, 0x60, 0x63, 0x12, 0xf5, 0x2b } };

HINSTANCE g_hinst = nullptr;
long g_cRef = 0;

// DLL entry point
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);
    
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        g_hinst = hModule;
        DisableThreadLibraryCalls(hModule);
        break;
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}

// Add/Release references to the DLL
void DllAddRef()
{
    InterlockedIncrement(&g_cRef);
}

void DllRelease()
{
    InterlockedDecrement(&g_cRef);
}

// Export functions for COM registration
STDAPI DllCanUnloadNow()
{
    return (g_cRef == 0) ? S_OK : S_FALSE;
}

// Forward declare class factory
class CCredentialProviderClassFactory;

// Class factory for our credential provider
class CCredentialProviderClassFactory : public IClassFactory
{
public:
    CCredentialProviderClassFactory() : m_cRef(1) { DllAddRef(); }
    virtual ~CCredentialProviderClassFactory() { DllRelease(); }

    // IUnknown
    STDMETHOD_(ULONG, AddRef)() { return InterlockedIncrement(&m_cRef); }
    STDMETHOD_(ULONG, Release)()
    {
        LONG cRef = InterlockedDecrement(&m_cRef);
        if (!cRef) delete this;
        return cRef;
    }
    STDMETHOD(QueryInterface)(REFIID riid, void** ppv)
    {
        static const QITAB qit[] =
        {
            QITABENT(CCredentialProviderClassFactory, IClassFactory),
            {0},
        };
        return QISearch(this, qit, riid, ppv);
    }

    // IClassFactory
    STDMETHOD(CreateInstance)(IUnknown* pUnkOuter, REFIID riid, void** ppv)
    {
        HRESULT hr = CLASS_E_NOAGGREGATION;
        
        if (pUnkOuter == nullptr)
        {
            hr = E_OUTOFMEMORY;
            COIDCCredentialProvider* pProvider = new(std::nothrow) COIDCCredentialProvider();
            if (pProvider)
            {
                hr = pProvider->QueryInterface(riid, ppv);
                pProvider->Release();
            }
        }
        
        return hr;
    }
    
    STDMETHOD(LockServer)(BOOL fLock)
    {
        if (fLock) DllAddRef();
        else DllRelease();
        return S_OK;
    }

private:
    LONG m_cRef;
};

// DllGetClassObject - Required for COM registration
STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv)
{
    HRESULT hr = CLASS_E_CLASSNOTAVAILABLE;
    
    if (IsEqualCLSID(rclsid, CLSID_OIDCCredentialProvider))
    {
        CCredentialProviderClassFactory* pClassFactory = new(std::nothrow) CCredentialProviderClassFactory();
        if (pClassFactory)
        {
            hr = pClassFactory->QueryInterface(riid, ppv);
            pClassFactory->Release();
        }
        else
        {
            hr = E_OUTOFMEMORY;
        }
    }
    
    return hr;
}

// DLL registration
STDAPI DllRegisterServer()
{
    HRESULT hr = S_OK;
    HKEY hKey = nullptr;
    HKEY hSubKey = nullptr;
    
    // Register the credential provider
    const WCHAR* szProviderPath = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\Credential Providers\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}";
    
    if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, szProviderPath, 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
    {
        // Set the credential provider DLL path
        WCHAR szModulePath[MAX_PATH];
        if (GetModuleFileName(g_hinst, szModulePath, ARRAYSIZE(szModulePath)))
        {
            RegSetValueEx(hKey, nullptr, 0, REG_SZ, (LPBYTE)szModulePath, (wcslen(szModulePath) + 1) * sizeof(WCHAR));
        }
        
        // Set the credential provider name
        const WCHAR* szProviderName = L"OIDC Credential Provider";
        RegSetValueEx(hKey, L"", 0, REG_SZ, (LPBYTE)szProviderName, (wcslen(szProviderName) + 1) * sizeof(WCHAR));
        
        RegCloseKey(hKey);
    }
    else
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
    }
    
    // Register COM class
    if (SUCCEEDED(hr))
    {
        const WCHAR* szCLSIDPath = L"SOFTWARE\\Classes\\CLSID\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}";
        
        if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, szCLSIDPath, 0, nullptr,
            REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
        {
            const WCHAR* szDescription = L"OIDC Credential Provider";
            RegSetValueEx(hKey, nullptr, 0, REG_SZ, (LPBYTE)szDescription, (wcslen(szDescription) + 1) * sizeof(WCHAR));
            
            // Create InprocServer32 subkey
            if (RegCreateKeyEx(hKey, L"InprocServer32", 0, nullptr,
                REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hSubKey, nullptr) == ERROR_SUCCESS)
            {
                WCHAR szModulePath[MAX_PATH];
                if (GetModuleFileName(g_hinst, szModulePath, ARRAYSIZE(szModulePath)))
                {
                    RegSetValueEx(hSubKey, nullptr, 0, REG_SZ, (LPBYTE)szModulePath, (wcslen(szModulePath) + 1) * sizeof(WCHAR));
                }
                
                const WCHAR* szThreadingModel = L"Apartment";
                RegSetValueEx(hSubKey, L"ThreadingModel", 0, REG_SZ, (LPBYTE)szThreadingModel, (wcslen(szThreadingModel) + 1) * sizeof(WCHAR));
                
                RegCloseKey(hSubKey);
            }
            
            RegCloseKey(hKey);
        }
    }
    
    // Create configuration registry key
    if (SUCCEEDED(hr))
    {
        const WCHAR* szConfigPath = L"SOFTWARE\\OIDC\\CredentialProvider";
        
        if (RegCreateKeyEx(HKEY_LOCAL_MACHINE, szConfigPath, 0, nullptr,
            REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS)
        {
            // Set default values (these should be configured by the administrator)
            const WCHAR* szDefaultTenant = L"your-tenant-id";
            const WCHAR* szDefaultClient = L"your-client-id";
            const WCHAR* szDefaultSecret = L"your-client-secret";
            
            RegSetValueEx(hKey, L"TenantId", 0, REG_SZ, (LPBYTE)szDefaultTenant, (wcslen(szDefaultTenant) + 1) * sizeof(WCHAR));
            RegSetValueEx(hKey, L"ClientId", 0, REG_SZ, (LPBYTE)szDefaultClient, (wcslen(szDefaultClient) + 1) * sizeof(WCHAR));
            RegSetValueEx(hKey, L"ClientSecret", 0, REG_SZ, (LPBYTE)szDefaultSecret, (wcslen(szDefaultSecret) + 1) * sizeof(WCHAR));
            
            RegCloseKey(hKey);
        }
    }
    
    // Create audit log directory using dynamic path
    std::wstring auditLogPath = GetAuditLogPath();
    CreateDirectoryW(auditLogPath.c_str(), nullptr);
    
    return hr;
}

STDAPI DllUnregisterServer()
{
    HRESULT hr = S_OK;
    
    // Remove credential provider registration
    RegDeleteTree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\Credential Providers\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}");
    
    // Remove COM registration
    RegDeleteTree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Classes\\CLSID\\{B5FD6F1D-129E-4BFF-9340-03606312F52B}");
    
    // Remove configuration (optional - you might want to keep this)
    // RegDeleteTree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OIDC\\CredentialProvider");
    
    return hr;
}

// Helper functions referenced by other modules
HINSTANCE GetModuleInstance()
{
    return g_hinst;
}

void DllAddRef();
void DllRelease();
