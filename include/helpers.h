#pragma once
#include "framework.h"
#include <string>

// Dynamic path helper functions
std::wstring GetAuditLogPath();
std::wstring GetTempLogPath();

// Helper function declarations
HRESULT GetStringRegKey(HKEY hKey, const std::wstring& strValueName, std::wstring& strValue);
HRESULT SetStringRegKey(HKEY hKey, const std::wstring& strValueName, const std::wstring& strValue);
std::wstring CreateGuidString();
HRESULT FieldDescriptorCopy(const CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR& rcpfd, CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR* pcpfd);
HRESULT KerbInteractiveUnlockLogonInit(PCWSTR pwzDomain, PCWSTR pwzUsername, PCWSTR pwzPassword, KERB_INTERACTIVE_UNLOCK_LOGON* pkiul);
HRESULT KerbInteractiveUnlockLogonPack(const KERB_INTERACTIVE_UNLOCK_LOGON& rkiul, BYTE** prgb, DWORD* pcb);
HRESULT RetrieveNegotiateAuthPackage(ULONG* pulAuthPackage);

// Resource IDs
#define IDB_TILE_IMAGE 101

// GUID for our OIDC credential provider  
// {B5FD6F1D-129E-4BFF-9340-03606312F52B}
DEFINE_GUID(CLSID_OIDCCredentialProvider, 
    0xb5fd6f1d, 0x129e, 0x4bff, 0x93, 0x40, 0x3, 0x60, 0x63, 0x12, 0xf5, 0x2b);