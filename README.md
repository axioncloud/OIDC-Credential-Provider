# OIDC Credential Provider for Windows

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

A Windows Credential Provider that enables OIDC (OpenID Connect) authentication on the Windows login screen. This credential provider integrates with your organization's OIDC identity provider to provide secure, modern authentication directly from the Windows lock screen.

![License](https://img.shields.io/badge/license-MIT-blue.svg)
![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11-blue.svg)
![Architecture](https://img.shields.io/badge/architecture-x64-blue.svg)

## Features

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- **OIDC Integration**: Seamless integration with OpenID Connect identity providers
- **Customizable Branding**: Configure display name and icon via Windows Registry
- **Enterprise Compliance**: Built-in compliance features for government and enterprise environments
- **Secure Authentication**: Encrypted credential storage and secure token handling
- **Modern UI**: Clean, user-friendly interface on Windows login screen
- **Fast Authentication**: Efficient authentication flow with minimal user interaction

## System Requirements

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- **Operating System**: Windows 10 (version 1903 or later) or Windows 11
- **Architecture**: x64 (64-bit)
- **Compiler**: LLVM/Clang 21.1.0+ or Visual Studio 2019/2022
- **Dependencies**: 
  - Windows SDK 10.0.19041.0 or later
- **Runtime Requirements**:
  - No external runtime dependencies (pure native C++)

## Quick Start

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### 1. Automatic Setup (Recommended)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```PowerShell
# Clone the repository

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
git clone https://github.com/your-org/oidc-credential-provider.git
cd oidc-credential-provider

# Build with automatic dependency installation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
.\build.ps1 -BuildInstaller -AutoInstallDependencies
```

This will automatically:
- Install Visual Studio Build Tools 2022 (if needed)
- Install .NET SDK 9.0 (if needed)
- Install WiX Toolset v6 (if needed)
- Build the credential provider and test application
- Create a Windows installer package

### 2. Manual Build

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```PowerShell
# Build the credential provider only

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
.\build.ps1

# Or build with installer (requires .NET SDK and WiX)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
.\build.ps1 -BuildInstaller
```

### 2. Install (Run as Administrator)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```PowerShell
# Install the credential provider

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
.\Register-OIDC.ps1
```

### 3. Configure (Optional)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Customize the display name and icon by editing the Windows Registry:

```
Location: HKEY_LOCAL_MACHINE\SOFTWARE\OIDCCredentialProvider\Configuration
- DisplayName (String): Your custom provider name
- IconPath (String): Path to your custom .ico file
```

### 4. Test

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Lock your screen (`Win + L`) to see the OIDC Credential Provider in action!

## Building from Source

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Prerequisites

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

#### Option 1: Visual Studio 2022 (Recommended)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **Install Visual Studio 2022**:
   - Download [Visual Studio 2022 Community](https://visualstudio.microsoft.com/vs/community/) (free)
   - During installation, select the following workloads:
     - **Desktop development with C++**
     - **.NET desktop development** (for C++/CLI support)
   - Individual components (automatically included with workloads above):
     - MSVC v143 - VS 2022 C++ x64/x86 build tools
     - Windows 10/11 SDK (latest version)
     - CMake tools for VS 2022
     - MSBuild support for LLVM (clang-cl) toolset

2. **Verify Installation**:
   ```powershell
   # Check Visual Studio installation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
   where msbuild
   where cl
   
   # Should show paths like:

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
   # C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
   # C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.xx.xxxxx\bin\Hostx64\x64\cl.exe

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
   ```

#### Option 2: Build Tools Only (Minimal Installation)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **Install Visual Studio 2022 Build Tools**:
   - Download [Build Tools for Visual Studio 2022](https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022)
   - During installation, select:
     - **C++ build tools** workload
     - **Windows 10/11 SDK** (10.0.19041.0 or later)
     - **.NET Framework 4.8 targeting pack**
     - **MSVC v143 - VS 2022 C++ x64/x86 build tools (latest)**

2. **Add LLVM/Clang (Optional)**:
   - Download from [LLVM Releases](https://github.com/llvm/llvm-project/releases/tag/llvmorg-21.1.0)
   - Install to `C:\Program Files\LLVM\`
   - Add `C:\Program Files\LLVM\bin` to your PATH
   - Note: Project will work with MSVC compiler if Clang is not available

#### Development Environment Verification

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Before building, verify your environment is properly configured:

```powershell
# Test 1: Check MSBuild availability

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
msbuild -version

# Test 2: Check Windows SDK

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
dir "C:\Program Files (x86)\Windows Kits\10\Include\" | Select-Object Name

# Test 3: Check .NET Framework targeting packs

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
dir "C:\Program Files (x86)\Reference Assemblies\Microsoft\Framework\.NETFramework\"

# Test 4: Check Visual Studio installation (if using full VS)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
where devenv

# Test 5: Test C++ compiler

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
where cl
cl /? 2>$null; if ($LASTEXITCODE -eq 0) { "✓ MSVC Available" } else { "✗ MSVC Not Found" }
```

#### Required Components Summary

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

| Component | Purpose | Installation Method |
|-----------|---------|-------------------|
| **MSVC v143 Compiler** | C++ compilation | VS 2022 or Build Tools |
| **Windows 10/11 SDK** | Windows API headers | VS Installer component |
| **.NET Framework 4.8** | C++/CLI support | VS Installer component |
| **MSBuild** | Build orchestration | Included with VS/Build Tools |
| **PowerShell 5.1+** | Build automation | Windows built-in |

### Build Steps

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

#### Step 1: Open Developer Environment

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

**Option A: Using Visual Studio 2022**
```powershell
# Open Developer PowerShell from Start Menu:

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
# Start → Visual Studio 2022 → Developer PowerShell for VS 2022

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
# OR launch from within VS: Tools → Command Line → Developer PowerShell

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
```

**Option B: Using Build Tools Only**
```powershell
# Open Developer Command Prompt for VS 2022 from Start Menu

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
# OR initialize manually in PowerShell:

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
& "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat"
```

#### Step 2: Navigate and Build

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```powershell
# Navigate to project directory

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
cd "C:\path\to\your\OIDC Credential Provider"

# Verify environment (optional but recommended)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
msbuild -version
where cl

# Clean previous builds (optional)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
Remove-Item -Recurse -Force build -ErrorAction SilentlyContinue

# Build the project

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
.\build_simple_oidc.bat
```

#### Step 3: Verify Build Success

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```powershell
# Check if DLL was created successfully

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
if (Test-Path "build\OIDCCredentialProvider.dll") {
    Write-Host "✓ Build successful! DLL created." -ForegroundColor Green
    Get-Item "build\OIDCCredentialProvider.dll" | Select-Object Name, Length, LastWriteTime
} else {
    Write-Host "✗ Build failed. Check error messages above." -ForegroundColor Red
}
```

#### Troubleshooting Build Issues

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

**Common Error: "MSBuild not found"**
```powershell
# Solution: Ensure Visual Studio Developer environment is active

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
where msbuild
# If not found, run VsDevCmd.bat (see Step 1, Option B)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
```

**Common Error: "Windows SDK not found"**
```powershell
# Check SDK installation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
dir "C:\Program Files (x86)\Windows Kits\10\Include\"
# If empty, reinstall Windows SDK through Visual Studio Installer

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
```

**Common Error: "cl.exe not found"**
```powershell
# Verify MSVC compiler installation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
where cl
# If not found, install "MSVC v143 build tools" through VS Installer

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
```

The build script will:
- Auto-detect available compiler (MSVC preferred, falls back to Clang if available)
- Compile all source files in the correct order
- Link the DLL with required Windows libraries
- Generate `build\OIDCCredentialProvider.dll`

### Build Output

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```
build/
├── OIDCCredentialProvider.dll    # Main credential provider DLL

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
├── OIDCCredentialProvider.lib    # Import library

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
├── OIDCCredentialProvider.exp    # Export file

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
└── *.obj                         # Object files

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
```

## Installation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Automatic Installation (Recommended)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Run the provided PowerShell script as Administrator:

```PowerShell
# Right-click PowerShell → "Run as Administrator"

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
.\Register-OIDC.ps1
```

This script will:
- Register the DLL with Windows
- Create registry configuration entries
- Set default display name and icon
- Verify successful installation

### Manual Installation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **Register the DLL**:
   ```cmd
   regsvr32 "build\OIDCCredentialProvider.dll"
   ```

2. **Create Registry Configuration**:
   ```
   [HKEY_LOCAL_MACHINE\SOFTWARE\OIDCCredentialProvider\Configuration]
   "DisplayName"="OIDC Authentication"
   "IconPath"="C:\\path\\to\\your\\icon.ico"
   ```

## Configuration

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### JSON Configuration File

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

The credential provider now uses a JSON configuration file (`settings.json`) located in the `resources` folder for comprehensive configuration management. This configuration system uses a lightweight native C++ JSON parser with no external dependencies.

**Benefits**: Pure native C++ implementation with no runtime dependencies, ensuring maximum compatibility and minimal system requirements.

#### Configuration Sections

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

The JSON configuration file contains the following main sections:

- **metadata**: Version and description information
- **oidc**: OpenID Connect provider settings (client ID, authority, scopes, etc.)
- **authentication**: User authentication rules and token validation settings
- **ui**: User interface customization (display name, theme, language)
- **security**: Security policies (token encryption, HTTPS requirements)
- **logging**: Logging configuration (levels, file paths, event log settings)
- **registry**: Windows Registry integration settings
- **networking**: Network and proxy configuration
- **compliance**: Enterprise compliance features (NIST 800-171, FIPS 140)
- **webview**: WebView2 settings for authentication UI
- **advanced**: Advanced features and performance tuning

#### Example JSON Configuration

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```json
{
  "oidc": {
    "clientId": "your-client-id",
    "authority": "https://login.microsoftonline.com/your-tenant",
    "scopes": ["openid", "profile", "email"]
  },
  "ui": {
    "providerName": "MyCompany SSO",
    "language": "en-US"
  },
  "security": {
    "requireHttps": true,
    "encryptTokens": true
  }
}
```

### Registry Settings (Legacy)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

The credential provider also supports legacy registry-based configuration:

| Key | Type | Description | Default |
|-----|------|-------------|---------|
| `DisplayName` | String | Text shown on login screen | "OIDC Authentication" |
| `IconPath` | String | Path to custom icon (.ico) | Built-in icon |

### Registry Location

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```
HKEY_LOCAL_MACHINE\SOFTWARE\OIDCCredentialProvider\Configuration
```

### Example Configuration

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```PowerShell
# Set custom display name

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
Set-ItemProperty -Path "HKLM:\SOFTWARE\OIDCCredentialProvider\Configuration" -Name "DisplayName" -Value "MyCompany SSO"

# Set custom icon

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
Set-ItemProperty -Path "HKLM:\SOFTWARE\OIDCCredentialProvider\Configuration" -Name "IconPath" -Value "C:\Company\Icons\logo.ico"
```

## OIDC Provider Configuration

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Supported OIDC Flows

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- Authorization Code Flow with PKCE
- Implicit Flow (not recommended for production)
- Hybrid Flow

### Required OIDC Endpoints

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Your OIDC provider must support:
- Authorization endpoint
- Token endpoint
- UserInfo endpoint (optional)
- JWKS endpoint for token validation

### Configuration Parameters

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

The credential provider can be configured for your OIDC provider by modifying the source code:

```cpp
// In OIDCAuthentication.cpp
const wchar_t* OIDC_AUTHORITY = L"https://your-provider.com";
const wchar_t* CLIENT_ID = L"your-client-id";
const wchar_t* REDIRECT_URI = L"https://localhost:8080/callback";
```

## Uninstallation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Automatic Uninstallation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Run the uninstall script as Administrator:

```PowerShell
.\Unregister-OIDC.ps1
```

### Manual Uninstallation

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **Unregister the DLL**:
   ```cmd
   regsvr32 /u "build\OIDCCredentialProvider.dll"
   ```

2. **Remove Registry Configuration**:
   ```cmd
   reg delete "HKLM\SOFTWARE\OIDCCredentialProvider" /f
   ```

## Troubleshooting

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Credential Provider Not Appearing

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **Check Registration**: Verify the DLL is registered
   ```cmd
   reg query "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers"
   ```

2. **Check Permissions**: Ensure you ran registration as Administrator

3. **Check DLL Location**: Verify `build\OIDCCredentialProvider.dll` exists

4. **Restart Windows**: Some changes require a system restart

### Authentication Failures

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **Check OIDC Configuration**: Verify your OIDC provider settings
2. **Check Network Connectivity**: Ensure the system can reach your OIDC provider
3. **Check Event Logs**: Look for errors in Windows Event Viewer under "Applications and Services Logs"

### Build Errors

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. **LLVM Not Found**: Ensure LLVM 21.1.0+ is installed and in PATH
2. **Windows SDK Missing**: Install Windows SDK 10.0.19041.0 or later
3. **Compilation Errors**: Check that all source files have OIDC naming (not OIDC)

## Development

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Project Structure

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

```
├── src/
│   ├── OIDCCredentialProvider.cpp    # Main credential provider

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
│   ├── OIDCCredentialProvider.h
│   ├── OIDCCredential.cpp            # Individual credential

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
│   ├── OIDCCredential.h
│   ├── OIDCAuthentication.cpp        # OIDC authentication logic

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
│   ├── OIDCAuthentication.h
│   └── ...
├── build_simple_oidc.bat            # Build script

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
├── Register-OIDC.ps1                # Installation script

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
├── Unregister-OIDC.ps1              # Uninstallation script

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
└── README.md                        # This file

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
```

### Key Components

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- **OIDCCredentialProvider**: Main COM object implementing `ICredentialProvider`
- **OIDCCredential**: Individual credential implementing `ICredentialProviderCredential`
- **OIDCAuthentication**: Handles OIDC protocol communication
- **EnterpriseCompliance**: Security compliance features

### Adding Features

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. Modify the appropriate source files
2. Update the build configuration if needed
3. Test with `build_simple_oidc.bat`
4. Re-register the DLL for testing

## Security Considerations

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- 🔐 **Credential Storage**: Client secrets are encrypted using Windows DPAPI
- 🛡️ **Network Security**: All OIDC communication uses HTTPS
- 🔒 **Token Handling**: Access tokens are securely stored and automatically cleaned up
- 📋 **Compliance**: Built-in NIST 800-171 compliance features
- 🚫 **No Plain Text**: No sensitive data stored in plain text

## Contributing

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. Fork the repository
2. Create a feature branch (`git checkout -b feature/amazing-feature`)
3. Commit your changes (`git commit -m 'Add some amazing feature'`)
4. Push to the branch (`git push origin feature/amazing-feature`)
5. Open a Pull Request

### Development Guidelines

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- Follow Microsoft COM coding standards
- Ensure all strings are Unicode (WCHAR/LPWSTR)
- Test on both Windows 10 and Windows 11
- Maintain backward compatibility when possible

## License

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

## Support

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- 📖 **Documentation**: See this README and inline code comments
- 🐛 **Bug Reports**: Open an issue on GitHub
- 💡 **Feature Requests**: Open an issue with the "enhancement" label
- 💬 **Questions**: Use GitHub Discussions

## Changelog

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

### Version 2.0.0 (Current)

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
- ✨ Renamed from OIDC to OIDC Credential Provider
- ✨ Added configurable display name and icon
- ✨ Updated to LLVM 21.1.0 toolchain
- ✨ Improved registry-based configuration
- 🐛 Fixed COM registration issues
- 🔧 Updated build system

### Version 1.0.0

[![Version](https://img.shields.io/badge/version-0.1.0-red)]
- 🎉 Initial release as OIDC Credential Provider
- 🔐 Basic OIDC authentication support
- 🛡️ NIST 800-171 compliance features

## Acknowledgments

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

- Microsoft Windows SDK team for credential provider APIs
- LLVM project for the modern C++ toolchain
- OpenID Foundation for OIDC specifications
- Windows security community for best practices

---

**Made with ❤️ for Windows security**

**Delegated Permissions:**
- `User.Read` - Sign in and read user profile
- `Device.Read` - Read user devices
- `UserAuthenticationMethod.Read` - Read user authentication methods

### 3. Authentication Configuration

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

1. Go to Authentication section
2. Configure the following:
   - **Allow public client flows**: No
   - **Supported account types**: Single tenant
   - **Certificates & secrets**: Create a new client secret

### 4. Conditional Access Policies

[![Version](https://img.shields.io/badge/version-0.1.0-red)]

Create conditional access policies to enforce MFA:

1. Navigate to Azure Active Directory > Security > Conditional Access
2. Create a new policy with the following settings:
   - **Users and groups**: Include target user groups
   - **Cloud apps**: All cloud apps
   - **Conditions**: Configure as needed for your environment
   - **Grant**: Require multi-factor authentication

### 5. Windows Hello for Business Configuration

[![Version](https://img.shields.io/badge/version-0.1.0-red)]


