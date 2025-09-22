# WiX Installer and CI/CD Documentation

## Overview

This project now includes a complete WiX Toolset installer and GitHub Actions CI/CD workflow for automated building and releasing of the OIDC Credential Provider.

## Installer Components

### Files Created

- **`installer/Product.wxs`** - Main WiX installer definition
- **`installer/OIDCCredentialProviderInstaller.wixproj`** - MSBuild project file
- **`installer/build-installer.ps1`** - PowerShell build script
- **`installer/License.rtf`** - End-user license agreement
- **`.github/workflows/release.yml`** - Complete CI/CD pipeline

### What Gets Packaged

The installer includes:

1. **OIDC Credential Provider DLL** (`OIDCCredentialProvider.dll`)
2. **Test Application** (`OIDCCredentialProviderTestApp.exe`)
3. **Configuration Files** (`settings.json`)
4. **Registration Scripts** (`Register-OIDC.ps1`, `Unregister-OIDC.ps1`)
5. **Debug Symbols** (`OIDCCredentialProvider.pdb`)
6. **Resources** (icons, etc.)

### Installation Structure

```
C:\Program Files\OIDC Credential Provider\
├── bin\
│   ├── OIDCCredentialProvider.dll
│   ├── OIDCCredentialProvider.pdb
│   └── AppIcon.ico
├── config\
│   └── settings.json
├── scripts\
│   ├── Register-OIDC.ps1
│   └── Unregister-OIDC.ps1
└── testapp\
    └── OIDCCredentialProviderTestApp.exe
```

## Prerequisites

### Development Environment

1. **.NET SDK 8.0+** ⭐ **NEW**
   - Download from: https://dotnet.microsoft.com/download
   - Or automatically installed via build script with `-AutoInstallDependencies`

2. **WiX Toolset v5** ⭐ **NEW**
   - Installed as .NET global tool: `dotnet tool install --global wix`
   - Or automatically installed via build script with `-AutoInstallDependencies`

3. **Visual Studio 2022** or **Build Tools**
   - Required for compiling the credential provider DLL
   - Download Build Tools: https://visualstudio.microsoft.com/build-tools/

### Automatic Dependency Installation

The build script can automatically install missing dependencies:

```powershell
# Build with automatic dependency installation
.\build.ps1 -BuildInstaller -AutoInstallDependencies
```

This will automatically:
- Install Chocolatey package manager (if not present)
- Install .NET SDK 8.0 via Chocolatey (if not present) 
- Install WiX Toolset v5 as a .NET global tool (if not present)

### Manual Installation

If you prefer to install dependencies manually:

```powershell
# Install .NET SDK via Chocolatey
choco install dotnet-8.0-sdk

# Install WiX Toolset as .NET global tool
dotnet tool install --global wix

# Verify installations
dotnet --version
dotnet wix --version
```
   - Required for modern WiX builds using `dotnet build`
   - Alternative: `choco install dotnet-sdk`

2. **WiX Toolset**
   - **Modern (Recommended)**: `dotnet tool install --global wix --version 5.0.0`
   - **Legacy**: Download from https://wixtoolset.org/
   - Required for building MSI installers

3. **Visual Studio Build Tools 2022**
   - Includes MSBuild for compiling the credential provider
   - Download from: https://visualstudio.microsoft.com/build-tools/

4. **PowerShell 5.1+**
   - For build automation scripts

### CI/CD Environment (GitHub Actions)

- Windows Server 2022 runner
- .NET SDK 8.0 (automatically installed)
- WiX .NET tool (automatically installed)
- MSBuild and Visual Studio Build Tools

## Building the Installer

### Local Development

1. **Install Prerequisites**
   ```powershell
   # Install .NET SDK first
   choco install dotnet-sdk
   
   # Then install WiX as a .NET global tool
   dotnet tool install --global wix --version 5.0.0
   # Install WiX Toolset from https://wixtoolset.org/
   ```

2. **Build the Main Project**
   ```powershell
   .\build.ps1 -Configuration Release
   ```

3. **Build the Installer**
   ```powershell
   cd installer
   .\build-installer.ps1 -Configuration Release
   ```

4. **Find Output**
   ```
   installer\bin\Release\OIDCCredentialProvider.msi
   ```

### Integrated Build (Recommended)

```powershell
# Build everything including installer using .NET SDK
.\build.ps1 -Configuration Release -BuildInstaller
```

This command will:
- Check for .NET SDK and WiX dependencies
- Build the credential provider DLL
- Use `dotnet build` to create the MSI installer
- Output installer to: `installer\bin\Release\*.msi`

### Manual Installer Build

```powershell
# Navigate to installer directory
cd installer

# Build with .NET SDK (modern approach)
dotnet build --configuration Release
```

## CI/CD Workflow

### Workflow Triggers

- **Push to main/develop branches** - Build and test
- **Git tags (v*)** - Build, test, and create release
- **Pull requests** - Build and test only
- **Manual dispatch** - Build with optional release

### Workflow Jobs

1. **Build Job**
   - Sets up build environment
   - Installs WiX Toolset
   - Downloads WebView2 SDK
   - Builds main project
   - Builds WiX installer
   - Uploads artifacts

2. **Test Job** (PR/manual only)
   - Downloads installer
   - Validates MSI format
   - Tests installer properties

3. **Release Job** (main/tags/manual)
   - Downloads build artifacts
   - Creates release packages
   - Generates checksums
   - Creates GitHub release
   - Uploads MSI and complete ZIP

### Artifacts Produced

1. **MSI Installer** - `OIDC-Credential-Provider-{version}-x64.msi`
2. **Complete Archive** - `OIDC-Credential-Provider-{version}-Complete.zip`
3. **Checksums** - `checksums.txt` with SHA256 hashes

## Release Process

### Automated Releases

1. **Create Git Tag**
   ```bash
   git tag v1.0.0
   git push origin v1.0.0
   ```

2. **GitHub Actions automatically:**
   - Builds project and installer
   - Runs tests
   - Creates GitHub release
   - Uploads installer and archives

### Manual Releases

1. **Go to GitHub Actions**
2. **Select "Build and Release" workflow**
3. **Click "Run workflow"**
4. **Enable "Create GitHub Release"**
5. **Run workflow**

## Installation Methods

### MSI Installer (Recommended)

```powershell
# Interactive installation
msiexec /i OIDCCredentialProvider.msi

# Silent installation
msiexec /i OIDCCredentialProvider.msi /quiet

# Installation with logging
msiexec /i OIDCCredentialProvider.msi /l*v install.log
```

### Manual Installation

1. Extract complete archive
2. Run `scripts\Register-OIDC.ps1` as Administrator

## Uninstallation

### MSI Uninstall

```powershell
# Interactive uninstall
msiexec /x OIDCCredentialProvider.msi

# Silent uninstall
msiexec /x OIDCCredentialProvider.msi /quiet
```

### Manual Uninstall

Run `scripts\Unregister-OIDC.ps1` as Administrator

## Security Features

### Code Signing (Future)

The workflow includes a placeholder for code signing. To implement:

1. Add code signing certificate to GitHub secrets
2. Install signing tools in workflow
3. Sign both DLL and MSI files

### Registry Integration

The installer automatically:
- Registers the credential provider in Windows
- Sets up proper COM registration
- Configures threading model

### Permissions

- Requires Administrator privileges
- Uses machine-wide installation
- Proper file permissions set

## Customization

### Branding

Edit these files to customize:
- `installer/License.rtf` - License agreement
- `installer/Banner.bmp` - Installer banner (493×58 pixels)
- `installer/Dialog.bmp` - Dialog background (493×312 pixels)

### Components

Modify `installer/Product.wxs` to:
- Add/remove components
- Change installation paths
- Modify registry entries
- Add custom actions

### Versioning

Version is automatically set from:
1. Git tags (e.g., v1.2.3)
2. Generated from date and build number

## Troubleshooting

### Common Issues

1. **WiX Toolset Not Found**
   - Install from https://wixtoolset.org/
   - Ensure PATH includes WiX bin directory

2. **Build Files Missing**
   - Run main build first: `.\build.ps1`
   - Check `build/` directory for required files

3. **Permission Errors**
   - Run PowerShell as Administrator
   - Check Windows execution policy

### Debugging

1. **Enable Verbose Logging**
   ```powershell
   .\build-installer.ps1 -Verbose
   ```

2. **Check MSI Properties**
   ```powershell
   # Use Orca or similar MSI viewer
   ```

3. **Installation Logs**
   ```powershell
   msiexec /i installer.msi /l*v install.log
   ```

## Future Enhancements

1. **Code Signing Integration**
2. **Multi-language Support**
3. **Custom Installation UI**
4. **Component Feature Selection**
5. **Automatic Updates**
6. **Configuration Import/Export**

## Support

For issues with the installer or CI/CD process:
1. Check GitHub Actions logs
2. Review installer build logs
3. Create issue with environment details