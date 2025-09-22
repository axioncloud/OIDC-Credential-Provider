#pragma once

#include "targetver.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <comdef.h>
#include <objbase.h>
#include <shobjidl.h>
#include <credentialprovider.h>
#include <ntsecapi.h>
#include <lm.h>
#include <winhttp.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#include <ncrypt.h>
#include <wincred.h>
#include <winuser.h>
#include <shlwapi.h>
#include <wtsapi32.h>
#include <userenv.h>

// WebView2 support (if available)
#ifdef WEBVIEW2_ENABLED
#include "WebView2.h"
#include <wil/com.h>
#include <wrl.h>
#endif

#include <string>
#include <vector>
#include <memory>
#include <map>
#include <mutex>
#include <chrono>
#include <functional>

// Simple JSON parsing helpers (no external dependency)
#include <regex>

// Missing Windows Credential Provider constants
#ifndef CPFG_CREDENTIAL_PROVIDER_LOGO
#define CPFG_CREDENTIAL_PROVIDER_LOGO                  1
#define CPFG_CREDENTIAL_PROVIDER_LABEL                 2
#define CPFG_LOGON_USERNAME                            3
#define CPFG_LOGON_PASSWORD                            4
#define CPFG_LOGON_SUBMIT                              5
#define CPFG_CREDENTIAL_PROVIDER_LINK                  6
#endif

// Missing types
#ifndef PCBYTE
typedef const BYTE* PCBYTE;
#endif

// NIST Event Types
#ifndef NIST_EVENT_INFO
#define NIST_EVENT_INFO                                1
#define NIST_EVENT_WARNING                             2
#define NIST_EVENT_ERROR                               3
#define NIST_EVENT_AUDIT                               4
#endif

// Missing security constants
#ifndef NEGOSSP_NAME_A
#define NEGOSSP_NAME_A "Negotiate"
#endif

// Windows Hello for Business constants
#ifndef WINBIO_INVALID_SESSION_HANDLE
#define WINBIO_INVALID_SESSION_HANDLE                  ((WINBIO_SESSION_HANDLE)0)
#endif

#ifndef MS_NGC_CRYPTO_PROVIDER
#define MS_NGC_CRYPTO_PROVIDER                         L"Microsoft Passport Key Storage Provider"
#endif

// Cryptography constants (if not available)
#ifndef CRYPT_STRING_BASE64
#define CRYPT_STRING_BASE64                            1
#define CRYPT_STRING_NOCRLF                            0x40000000
#endif

// Additional Windows includes for missing functions
#include <wincrypt.h>
#include <ntstatus.h>

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

// External DLL functions
extern void DllAddRef();
extern void DllRelease();

// Helper functions
HRESULT FieldDescriptorCopy(const CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR& rcpfd, CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* pcpfd);

#pragma comment(lib, "credui.lib")
#pragma comment(lib, "secur32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "ncrypt.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "userenv.lib")

// Declare our CLSID (defined in Dll.cpp)
// {B5FD6F1D-129E-4BFF-9340-03606312F52B}
EXTERN_C const GUID CLSID_OIDCCredentialProvider;

// Legacy CLSID for backward compatibility
// Legacy compatibility - these macros are deprecated
// #define CLSID_OIDCCredentialProvider CLSID_OIDCCredentialProvider

// NIST 800-171 Security Requirements
#define NIST_MAX_LOGIN_ATTEMPTS 3
#define NIST_SESSION_TIMEOUT_MINUTES 30
#define NIST_PASSWORD_MIN_LENGTH 12
// Dynamic audit log path - constructed at runtime using GetWindowsDirectory()
#define NIST_AUDIT_LOG_SUBPATH L"\\Logs\\OIDCCredentialProvider\\"

// OIDC Configuration Registry Paths
#define OIDC_CONFIG_PATH L"SOFTWARE\\OIDCCredentialProvider"
#define OIDC_DISPLAY_PATH L"SOFTWARE\\OIDCCredentialProvider\\Display"

// Azure AD Configuration
#define AZURE_AD_ENDPOINT L"https://login.microsoftonline.com/"
#define AZURE_AD_SCOPE L"https://graph.microsoft.com/.default"
#define AZURE_CLIENT_ID L"your-azure-app-client-id" // Replace with actual Azure App registration client ID
