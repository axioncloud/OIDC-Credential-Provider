# OIDC Credential Provider - Build Script
param(
    [string]$Configuration = "Debug",
    [string]$Platform = "x64", 
    [switch]$Clean = $false,
    [switch]$BuildInstaller = $false,
    [switch]$AutoInstallDependencies = $false,
    [switch]$IncrementVersion = $false,
    [switch]$TagRelease = $false
)

Write-Host "OIDC Credential Provider - Build System" -ForegroundColor Green
Write-Host "================================================" -ForegroundColor Green

# Handle version increment if requested
if ($IncrementVersion) {
    Write-Host "Incrementing build version..." -ForegroundColor Cyan
    $versionScript = Join-Path $PSScriptRoot "version.ps1"
    if (Test-Path $versionScript) {
        & $versionScript -Action increment -Component build
        if ($LASTEXITCODE -ne 0) {
            Write-Host "ERROR Version increment failed!" -ForegroundColor Red
            exit 1
        }
    } else {
 Write-Host "Build completed successfully!" -ForegroundColor Green

# Handle git tagging if requested
if ($TagRelease) {
    Write-Host "Creating git release tag..." -ForegroundColor Cyan
    $versionScript = Join-Path $PSScriptRoot "version.ps1"
    if (Test-Path $versionScript) {
        & $versionScript -Action tag
        if ($LASTEXITCODE -eq 0) {
            Write-Host "Release tagged successfully!" -ForegroundColor Green
        } else {
            Write-Host "WARNING Release tagging failed" -ForegroundColor Yellow
        }
    } else {
        Write-Host "WARNING version.ps1 not found, skipping release tagging" -ForegroundColor Yellow
    }
}      Write-Host "WARNING version.ps1 not found, skipping version increment" -ForegroundColor Yellow
    }
    Write-Host ""
}

# Check for project configuration file
$vsconfigPath = Join-Path $PSScriptRoot "OIDCCredentialProvider.vsconfig"
if (Test-Path $vsconfigPath) {
    Write-Host "✓ Project configuration file found: OIDCCredentialProvider.vsconfig" -ForegroundColor Green
    Write-Host "  This file will be used for automatic VS Build Tools installation" -ForegroundColor Gray
} else {
    Write-Host "⚠ Project configuration file missing: OIDCCredentialProvider.vsconfig" -ForegroundColor Yellow
    Write-Host "  Default components will be used for VS Build Tools installation" -ForegroundColor Gray
}
Write-Host ""

# Function to check .NET SDK
function Test-DotNetSDK {
    Write-Host "Checking .NET SDK..." -ForegroundColor Cyan
    
    try {
        # Check if dotnet command exists and is functional
        $dotnetVersion = & dotnet --version 2>$null
        if ($LASTEXITCODE -eq 0 -and ![string]::IsNullOrWhiteSpace($dotnetVersion)) {
            Write-Host "OK .NET SDK found: v$dotnetVersion" -ForegroundColor Green
            
            # Additional verification - check if we can run dotnet commands
            $sdkList = & dotnet --list-sdks 2>$null
            if ($LASTEXITCODE -eq 0) {
                return $true
            }
        }
    }
    catch {
        # dotnet command failed
    }
    
    # Try alternative paths where .NET might be installed
    $dotnetPaths = @(
        "$env:ProgramFiles\dotnet\dotnet.exe",
        "$env:ProgramFiles(x86)\dotnet\dotnet.exe",
        "$env:USERPROFILE\.dotnet\dotnet.exe"
    )
    
    foreach ($path in $dotnetPaths) {
        if (Test-Path $path) {
            try {
                $version = & $path --version 2>$null
                if ($LASTEXITCODE -eq 0 -and ![string]::IsNullOrWhiteSpace($version)) {
                    Write-Host "OK .NET SDK found at: $path (v$version)" -ForegroundColor Green
                    # Add to PATH if not already there
                    $dotnetDir = Split-Path $path -Parent
                    if ($env:PATH -notlike "*$dotnetDir*") {
                        $env:PATH = "$env:PATH;$dotnetDir"
                    }
                    return $true
                }
            }
            catch {
                # This path didn't work
            }
        }
    }
    
    Write-Host "WARNING .NET SDK not found" -ForegroundColor Yellow
    Write-Host "  Install from: https://dotnet.microsoft.com/download" -ForegroundColor Gray
    Write-Host "  Or use Chocolatey: choco install dotnet-sdk" -ForegroundColor Gray
    return $false
}

# Function to check WiX Toolset
function Test-WixToolset {
    Write-Host "Checking WiX Toolset..." -ForegroundColor Cyan
    
    # First check if .NET SDK is available (required for modern WiX)
    $dotnetAvailable = $false
    try {
        $dotnetVersion = & dotnet --version 2>$null
        if ($LASTEXITCODE -eq 0) {
            $dotnetAvailable = $true
        }
    }
    catch {
        # dotnet not available
    }
    
    # Modern WiX (v4+) uses .NET SDK and dotnet build
    if ($dotnetAvailable) {
        try {
            $wixCheck = & dotnet wix --version 2>$null
            if ($LASTEXITCODE -eq 0 -and ![string]::IsNullOrWhiteSpace($wixCheck)) {
                Write-Host "OK WiX .NET tool found: $wixCheck" -ForegroundColor Green
                return $true
            }
        }
        catch {
            # WiX .NET tool not found
        }
        
        # Check if WiX is available via dotnet tool list
        try {
            $toolList = & dotnet tool list --global 2>$null
            if ($LASTEXITCODE -eq 0 -and $toolList -like "*wix*") {
                Write-Host "OK WiX .NET tool found in global tools" -ForegroundColor Green
                return $true
            }
        }
        catch {
            # Tool list failed
        }
    }
    
    # Legacy WiX Toolset locations
    $WixPaths = @(
        "${env:WIX}bin\candle.exe",
        "${env:ProgramFiles(x86)}\WiX Toolset v3.11\bin\candle.exe",
        "${env:ProgramFiles}\WiX Toolset v3.11\bin\candle.exe",
        "${env:ProgramFiles(x86)}\WiX Toolset v3.14\bin\candle.exe",
        "${env:ProgramFiles}\WiX Toolset v3.14\bin\candle.exe",
        "${env:ProgramFiles(x86)}\WiX Toolset v4.0\bin\candle.exe",
        "${env:ProgramFiles}\WiX Toolset v4.0\bin\candle.exe"
    )
    
    foreach ($path in $WixPaths) {
        if (Test-Path $path) {
            Write-Host "OK WiX Toolset found: $path" -ForegroundColor Green
            return $true
        }
    }
    
    Write-Host "WARNING WiX Toolset not found" -ForegroundColor Yellow
    if ($dotnetAvailable) {
        Write-Host "  Install .NET WiX: dotnet tool install --global wix" -ForegroundColor Gray
    } else {
        Write-Host "  Install .NET SDK first, then: dotnet tool install --global wix" -ForegroundColor Gray
    }
    Write-Host "  Or legacy WiX from: https://wixtoolset.org/" -ForegroundColor Gray
    return $false
}

# Function to install .NET SDK automatically
function Install-DotNetSDK {
    Write-Host "Installing .NET SDK..." -ForegroundColor Yellow
    
    try {
        # Check if Chocolatey is available
        $chocoAvailable = Get-Command choco -ErrorAction SilentlyContinue
        if ($chocoAvailable) {
            Write-Host "Installing .NET SDK via Chocolatey..." -ForegroundColor Cyan
            & choco install dotnet-8.0-sdk -y
            
            if ($LASTEXITCODE -eq 0) {
                Write-Host "✓ .NET SDK installed successfully via Chocolatey!" -ForegroundColor Green
                # Refresh environment variables
                $env:PATH = [System.Environment]::GetEnvironmentVariable("PATH", "Machine") + ";" + [System.Environment]::GetEnvironmentVariable("PATH", "User")
                
                # Wait a moment and verify
                Start-Sleep -Seconds 3
                if (Test-DotNetSDK) {
                    return $true
                } else {
                    Write-Host "❌ Chocolatey installation verification failed, trying manual install..." -ForegroundColor Yellow
                }
            } else {
                Write-Host "❌ Chocolatey installation failed, trying manual install..." -ForegroundColor Yellow
            }
        }
        
        # Fall back to official .NET install script
        Write-Host "Downloading .NET SDK installer script..." -ForegroundColor Cyan
        
        # Use the official .NET install script
        $installScript = "$env:TEMP\dotnet-install.ps1"
        Invoke-WebRequest -Uri "https://dot.net/v1/dotnet-install.ps1" -OutFile $installScript -UseBasicParsing
        
        # Install .NET SDK 8.0 to the standard location
        Write-Host "Running .NET SDK installer..." -ForegroundColor Cyan
        $dotnetInstallDir = "$env:ProgramFiles\dotnet"
        
        & powershell.exe -ExecutionPolicy Bypass -File $installScript -Channel 8.0 -InstallDir $dotnetInstallDir -NoPath
        
        # Manually add to system PATH
        $currentPath = [Environment]::GetEnvironmentVariable("Path", "Machine")
        if ($currentPath -notlike "*$dotnetInstallDir*") {
            Write-Host "Adding .NET SDK to system PATH..." -ForegroundColor Cyan
            [Environment]::SetEnvironmentVariable("Path", "$currentPath;$dotnetInstallDir", "Machine")
        }
        
        # Update current session PATH
        $env:PATH = [System.Environment]::GetEnvironmentVariable("PATH", "Machine") + ";" + [System.Environment]::GetEnvironmentVariable("PATH", "User")
        
        # Clean up
        Remove-Item $installScript -ErrorAction SilentlyContinue
        
        # Wait for installation to complete and verify
        Write-Host "Verifying .NET SDK installation..." -ForegroundColor Cyan
        Start-Sleep -Seconds 5
        
        # Try multiple verification attempts
        for ($i = 1; $i -le 3; $i++) {
            if (Test-DotNetSDK) {
                Write-Host "✓ .NET SDK installed and verified successfully!" -ForegroundColor Green
                return $true
            }
            Write-Host "Verification attempt $i failed, retrying..." -ForegroundColor Yellow
            Start-Sleep -Seconds 2
        }
        
        Write-Host "❌ .NET SDK installation verification failed after multiple attempts" -ForegroundColor Red
        return $false
    }
    catch {
        Write-Host "❌ .NET SDK installation failed: $($_.Exception.Message)" -ForegroundColor Red
        Write-Host "Please install manually from: https://dotnet.microsoft.com/download" -ForegroundColor Yellow
        return $false
    }
}

# Function to install WiX Toolset automatically
function Install-WixToolset {
    Write-Host "Installing WiX Toolset..." -ForegroundColor Yellow
    
    # First ensure .NET SDK is available
    if (-not (Test-DotNetSDK)) {
        Write-Host "Installing .NET SDK first (required for WiX)..." -ForegroundColor Cyan
        if (-not (Install-DotNetSDK)) {
            Write-Host "❌ Cannot install WiX without .NET SDK" -ForegroundColor Red
            return $false
        }
        
        # Give .NET SDK a moment to be available
        Write-Host "Waiting for .NET SDK to be available..." -ForegroundColor Cyan
        Start-Sleep -Seconds 3
        
        # Verify .NET SDK is working before proceeding
        if (-not (Test-DotNetSDK)) {
            Write-Host "❌ .NET SDK still not available after installation" -ForegroundColor Red
            return $false
        }
    }
    
    try {
        Write-Host "Installing WiX as .NET global tool..." -ForegroundColor Cyan
        
        # First try to install the latest stable version
        $wixInstall = & dotnet tool install --global wix 2>&1
        
        if ($LASTEXITCODE -eq 0) {
            Write-Host "✓ WiX .NET tool installed successfully!" -ForegroundColor Green
            
            # Verify installation
            Start-Sleep -Seconds 2
            if (Test-WixToolset) {
                return $true
            } else {
                Write-Host "❌ WiX installation verification failed" -ForegroundColor Red
                return $false
            }
        } else {
            # Check if it's already installed
            if ($wixInstall -like "*already installed*" -or $wixInstall -like "*Tool 'wix' is already installed*") {
                Write-Host "✓ WiX .NET tool already installed" -ForegroundColor Green
                return $true
            }
            
            Write-Host "❌ WiX installation failed: $wixInstall" -ForegroundColor Red
            return $false
        }
    }
    catch {
        Write-Host "❌ WiX installation failed: $($_.Exception.Message)" -ForegroundColor Red
        Write-Host "Please install manually: dotnet tool install --global wix" -ForegroundColor Yellow
        return $false
    }
}

# Function to install Chocolatey if not present
function Install-Chocolatey {
    Write-Host "Installing Chocolatey package manager..." -ForegroundColor Yellow
    
    try {
        # Check if already installed
        $chocoAvailable = Get-Command choco -ErrorAction SilentlyContinue
        if ($chocoAvailable) {
            Write-Host "✓ Chocolatey already installed" -ForegroundColor Green
            return $true
        }
        
        # Install Chocolatey
        Write-Host "Downloading and installing Chocolatey..." -ForegroundColor Cyan
        Set-ExecutionPolicy Bypass -Scope Process -Force
        [System.Net.ServicePointManager]::SecurityProtocol = [System.Net.ServicePointManager]::SecurityProtocol -bor 3072
        Invoke-Expression ((New-Object System.Net.WebClient).DownloadString('https://community.chocolatey.org/install.ps1'))
        
        # Refresh environment variables
        $env:PATH = [System.Environment]::GetEnvironmentVariable("PATH", "Machine") + ";" + [System.Environment]::GetEnvironmentVariable("PATH", "User")
        
        # Verify installation
        $chocoAvailable = Get-Command choco -ErrorAction SilentlyContinue
        if ($chocoAvailable) {
            Write-Host "✓ Chocolatey installed successfully!" -ForegroundColor Green
            return $true
        } else {
            Write-Host "❌ Chocolatey installation verification failed" -ForegroundColor Red
            return $false
        }
    }
    catch {
        Write-Host "❌ Chocolatey installation failed: $($_.Exception.Message)" -ForegroundColor Red
        Write-Host "Please install manually from: https://chocolatey.org/install" -ForegroundColor Yellow
        return $false
    }
}

# Function to install Visual Studio Build Tools automatically
function Install-VisualStudioBuildTools {
    Write-Host "Installing Visual Studio Build Tools..." -ForegroundColor Yellow
    
    try {
        # Check for vsconfig file in project directory
        $vsconfigPath = Join-Path $PSScriptRoot "OIDCCredentialProvider.vsconfig"
        $useVsconfig = Test-Path $vsconfigPath
        
        if ($useVsconfig) {
            Write-Host "✓ Found OIDCCredentialProvider.vsconfig - using project-specific configuration" -ForegroundColor Green
        } else {
            Write-Host "⚠ OIDCCredentialProvider.vsconfig not found - using default components" -ForegroundColor Yellow
        }
        
        # Check if Chocolatey is available first (but prefer direct download for better control)
        $chocoAvailable = Get-Command choco -ErrorAction SilentlyContinue
        if ($chocoAvailable -and -not $useVsconfig) {
            Write-Host "Installing Visual Studio Build Tools via Chocolatey..." -ForegroundColor Cyan
            & choco install visualstudio2022buildtools --package-parameters "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" -y
            
            if ($LASTEXITCODE -eq 0) {
                Write-Host "✓ Visual Studio Build Tools installed successfully via Chocolatey!" -ForegroundColor Green
                return $true
            } else {
                Write-Host "❌ Chocolatey installation failed, trying direct download..." -ForegroundColor Yellow
            }
        }
        
        # Direct download from Microsoft (preferred method)
        Write-Host "Downloading Visual Studio Build Tools installer..." -ForegroundColor Cyan
        $installerUrl = "https://aka.ms/vs/17/release/vs_BuildTools.exe"
        $installerPath = "$env:TEMP\vs_BuildTools.exe"
        
        # Download installer with progress indication
        Write-Host "Downloading from: $installerUrl" -ForegroundColor Gray
        try {
            Invoke-WebRequest -Uri $installerUrl -OutFile $installerPath -UseBasicParsing
            Write-Host "✓ Download completed: $installerPath" -ForegroundColor Green
        }
        catch {
            Write-Host "❌ Download failed: $($_.Exception.Message)" -ForegroundColor Red
            throw "Failed to download VS Build Tools installer"
        }
        
        # Verify download
        if (-not (Test-Path $installerPath) -or (Get-Item $installerPath).Length -lt 1MB) {
            throw "Downloaded installer appears to be invalid or corrupted"
        }
        
        # Install with project-specific vsconfig or default workload
        Write-Host "Running Visual Studio Build Tools installer..." -ForegroundColor Cyan
        Write-Host "This may take several minutes..." -ForegroundColor Gray
        
        if ($useVsconfig) {
            Write-Host "Using configuration file: $vsconfigPath" -ForegroundColor Cyan
            $installArgs = @(
                "--quiet",
                "--wait",
                "--config", $vsconfigPath
            )
        } else {
            Write-Host "Using default C++ build tools configuration" -ForegroundColor Cyan
            $installArgs = @(
                "--quiet",
                "--wait", 
                "--add", "Microsoft.VisualStudio.Workload.VCTools",
                "--add", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                "--add", "Microsoft.VisualStudio.Component.Windows11SDK.26100",
                "--add", "Microsoft.VisualStudio.Component.Windows11SDK.22621",
                "--add", "Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset",
                "--add", "Microsoft.VisualStudio.Component.VC.Llvm.Clang",
                "--add", "Microsoft.Component.MSBuild",
                "--add", "Microsoft.Net.Component.4.8.SDK"
            )
        }
        
        Write-Host "Installation command line:" -ForegroundColor Gray
        Write-Host "  $installerPath $($installArgs -join ' ')" -ForegroundColor Gray
        
        $process = Start-Process -FilePath $installerPath -ArgumentList $installArgs -Wait -PassThru
        
        # Clean up installer
        Remove-Item $installerPath -ErrorAction SilentlyContinue
        
        # Check exit codes
        if ($process.ExitCode -eq 0) {
            Write-Host "✓ Visual Studio Build Tools installed successfully!" -ForegroundColor Green
            return $true
        } elseif ($process.ExitCode -eq 3010) {
            Write-Host "✓ Visual Studio Build Tools installed successfully!" -ForegroundColor Green
            Write-Host "⚠ A system restart is required to complete the installation" -ForegroundColor Yellow
            return $true
        } else {
            Write-Host "❌ Visual Studio Build Tools installation failed with exit code: $($process.ExitCode)" -ForegroundColor Red
            
            # Provide helpful guidance for common exit codes
            switch ($process.ExitCode) {
                -1073720687 { Write-Host "  This usually indicates a reboot is required from a previous installation" -ForegroundColor Yellow }
                -2147205120 { Write-Host "  Installation was cancelled or blocked by policy" -ForegroundColor Yellow }
                5 { Write-Host "  Access denied - ensure running as Administrator" -ForegroundColor Yellow }
                default { Write-Host "  Check Windows Event Log for more details" -ForegroundColor Yellow }
            }
            return $false
        }
    }
    catch {
        Write-Host "❌ Visual Studio Build Tools installation failed: $($_.Exception.Message)" -ForegroundColor Red
        Write-Host "Please install manually from: https://visualstudio.microsoft.com/downloads/#build-tools-for-visual-studio-2022" -ForegroundColor Yellow
        if ($useVsconfig) {
            Write-Host "Use the provided vsconfig file: --config `"$vsconfigPath`"" -ForegroundColor Yellow
        }
        return $false
    }
}

# Function to find MSBuild executable
function Find-MSBuild {
    param($VsDevCmdPath)
    
    if (-not $VsDevCmdPath) {
        return $null
    }
    
    # Extract the VS installation directory from VsDevCmd path
    # VsDevCmd is typically at: ...\Visual Studio\2022\{Edition}\Common7\Tools\VsDevCmd.bat
    $vsInstallDir = Split-Path (Split-Path (Split-Path $VsDevCmdPath -Parent) -Parent) -Parent
    
    # Try to find MSBuild in the standard location
    $msbuildPath = Join-Path $vsInstallDir "MSBuild\Current\Bin\MSBuild.exe"
    
    if (Test-Path $msbuildPath) {
        Write-Host "✓ MSBuild found: $msbuildPath" -ForegroundColor Green
        return $msbuildPath
    }
    
    # Fallback: search for MSBuild in common locations
    $msbuildPaths = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
    )
    
    foreach ($path in $msbuildPaths) {
        if (Test-Path $path) {
            Write-Host "✓ MSBuild found: $path" -ForegroundColor Green
            return $path
        }
    }
    
    Write-Host "❌ MSBuild not found!" -ForegroundColor Red
    return $null
}

# Function to verify Visual Studio installation has required components
function Test-VisualStudioComponents {
    Write-Host "Verifying Visual Studio components..." -ForegroundColor Cyan
    
    $VsDevCmd = Find-VisualStudio
    if (-not $VsDevCmd) {
        return $false
    }
    
    # Test for required tools
    $requiredTools = @{
        "MSBuild" = @(
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe",
            "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe",
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\*\MSBuild\Current\Bin\MSBuild.exe",
            "${env:ProgramFiles}\Microsoft Visual Studio\2022\*\MSBuild\Current\Bin\MSBuild.exe"
        )
        "MSVC Compiler" = @(
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe",
            "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe",
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe",
            "${env:ProgramFiles}\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe"
        )
        "Windows SDK" = @(
            "${env:ProgramFiles(x86)}\Windows Kits\10\Include\*\um\windows.h",
            "${env:ProgramFiles}\Windows Kits\10\Include\*\um\windows.h"
        )
    }
    
    $allComponentsFound = $true
    
    foreach ($tool in $requiredTools.Keys) {
        $found = $false
        foreach ($path in $requiredTools[$tool]) {
            if (Get-ChildItem $path -ErrorAction SilentlyContinue) {
                Write-Host "  ✓ $tool found" -ForegroundColor Green
                $found = $true
                break
            }
        }
        if (-not $found) {
            Write-Host "  ✗ $tool not found" -ForegroundColor Red
            $allComponentsFound = $false
        }
    }
    
    if ($allComponentsFound) {
        Write-Host "OK All required Visual Studio components are available" -ForegroundColor Green
    } else {
        Write-Host "WARNING Some Visual Studio components are missing" -ForegroundColor Yellow
        Write-Host "  Consider reinstalling with the OIDCCredentialProvider.vsconfig file" -ForegroundColor Gray
    }
    
    return $allComponentsFound
}

# Function to find Visual Studio
function Find-VisualStudio {
    Write-Host "Checking for Visual Studio Build Tools..." -ForegroundColor Cyan
    
    # Common installation paths for VS 2022
    $VsPaths = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Preview\Common7\Tools\VsDevCmd.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Preview\Common7\Tools\VsDevCmd.bat"
    )
    
    foreach ($path in $VsPaths) {
        if (Test-Path $path) {
            $edition = Split-Path (Split-Path (Split-Path $path -Parent) -Parent) -Leaf
            Write-Host "OK Visual Studio Build Tools found ($edition edition)" -ForegroundColor Green
            Write-Host "   Location: $path" -ForegroundColor Gray
            return $path
        }
    }
    
    # Additional check for MSBuild directly
    $msbuildPaths = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
    )
    
    foreach ($path in $msbuildPaths) {
        if (Test-Path $path) {
            $edition = Split-Path (Split-Path (Split-Path (Split-Path $path -Parent) -Parent) -Parent) -Leaf
            Write-Host "OK MSBuild found ($edition edition)" -ForegroundColor Green
            Write-Host "   Location: $path" -ForegroundColor Gray
            # Return the corresponding VsDevCmd.bat path
            $vsDevCmd = Join-Path (Split-Path (Split-Path (Split-Path $path -Parent) -Parent) -Parent) "Common7\Tools\VsDevCmd.bat"
            if (Test-Path $vsDevCmd) {
                return $vsDevCmd
            }
        }
    }
    
    Write-Host "ERROR Visual Studio Build Tools not found!" -ForegroundColor Red
    Write-Host "  Searched locations:" -ForegroundColor Gray
    foreach ($path in $VsPaths) {
        Write-Host "    - $path" -ForegroundColor Gray
    }
    return $null
}

# Change to script directory
Set-Location $PSScriptRoot

# Check dependencies
Write-Host "Checking build dependencies..." -ForegroundColor Cyan

$dependenciesPassed = $true

# Find Visual Studio
$VsDevCmd = Find-VisualStudio
if (-not $VsDevCmd) {
    if ($AutoInstallDependencies) {
        Write-Host "Attempting to install Visual Studio Build Tools automatically..." -ForegroundColor Yellow
        $vsInstalled = Install-VisualStudioBuildTools
        if ($vsInstalled) {
            # Re-check for Visual Studio after installation
            $VsDevCmd = Find-VisualStudio
            if ($VsDevCmd) {
                # Verify components are properly installed
                Test-VisualStudioComponents | Out-Null
            } else {
                Write-Host "ERROR Failed to detect Visual Studio after installation!" -ForegroundColor Red
                Write-Host "A system restart may be required." -ForegroundColor Yellow
                $dependenciesPassed = $false
            }
        } else {
            Write-Host "ERROR Failed to install Visual Studio Build Tools automatically!" -ForegroundColor Red
            $dependenciesPassed = $false
        }
    } else {
        Write-Host "ERROR Visual Studio Build Tools required!" -ForegroundColor Red
        Write-Host "  Run with -AutoInstallDependencies to install automatically" -ForegroundColor Gray
        Write-Host "  Or install manually from: https://aka.ms/vs/17/release/vs_BuildTools.exe" -ForegroundColor Gray
        $vsconfigPath = Join-Path $PSScriptRoot "OIDCCredentialProvider.vsconfig"
        if (Test-Path $vsconfigPath) {
            Write-Host "  Use project configuration: --config `"$vsconfigPath`"" -ForegroundColor Gray
        }
        $dependenciesPassed = $false
    }
} else {
    # VS found, but verify components
    Test-VisualStudioComponents | Out-Null
}

# Check .NET SDK (required for WiX)
$dotnetAvailable = Test-DotNetSDK
if ($BuildInstaller -and -not $dotnetAvailable) {
    if ($AutoInstallDependencies) {
        Write-Host "Attempting to install .NET SDK automatically..." -ForegroundColor Yellow
        $dotnetAvailable = Install-DotNetSDK
        if (-not $dotnetAvailable) {
            Write-Host "ERROR Failed to install .NET SDK automatically!" -ForegroundColor Red
            $dependenciesPassed = $false
        }
    } else {
        Write-Host "ERROR .NET SDK is required for WiX installer builds!" -ForegroundColor Red
        Write-Host "  Run with -AutoInstallDependencies to install automatically" -ForegroundColor Gray
        Write-Host "  Or install manually from: https://dotnet.microsoft.com/download" -ForegroundColor Gray
        $dependenciesPassed = $false
    }
}

# Check WiX Toolset if installer build requested
$wixAvailable = Test-WixToolset
if ($BuildInstaller -and -not $wixAvailable) {
    if ($AutoInstallDependencies) {
        Write-Host "Attempting to install WiX Toolset automatically..." -ForegroundColor Yellow
        $wixAvailable = Install-WixToolset
        if (-not $wixAvailable) {
            Write-Host "ERROR Failed to install WiX Toolset automatically!" -ForegroundColor Red
            $dependenciesPassed = $false
        }
    } else {
        Write-Host "ERROR WiX Toolset required for installer builds!" -ForegroundColor Red
        Write-Host "  Run with -AutoInstallDependencies to install automatically" -ForegroundColor Gray
        Write-Host "  Or install manually: dotnet tool install --global wix" -ForegroundColor Gray
        $dependenciesPassed = $false
    }
}

if (-not $dependenciesPassed) {
    Write-Host "ERROR Some dependencies are missing!" -ForegroundColor Red
    exit 1
}

Write-Host "OK All dependencies verified!" -ForegroundColor Green

# Clean if requested
if ($Clean) {
    Write-Host "Cleaning previous builds..." -ForegroundColor Cyan
    if (Test-Path "build") { Remove-Item "build" -Recurse -Force }
    if (Test-Path "x64") { Remove-Item "x64" -Recurse -Force }
    Write-Host "OK Clean completed" -ForegroundColor Green
}

# Build the project
Write-Host ""
Write-Host "Building OIDC Credential Provider..." -ForegroundColor Cyan

if (-not $VsDevCmd) {
    Write-Host "ERROR Cannot build without Visual Studio" -ForegroundColor Red
    exit 1
}

# Find MSBuild executable
$MSBuildPath = Find-MSBuild $VsDevCmd
if (-not $MSBuildPath) {
    Write-Host "ERROR MSBuild not found!" -ForegroundColor Red
    exit 1
}

try {
    $buildArgs = @(
        "OIDCCredentialProvider.vcxproj",
        "/p:Configuration=$Configuration",
        "/p:Platform=$Platform",
        "/v:minimal",
        "/nologo"
    )

    Write-Host "Using MSBuild: $MSBuildPath" -ForegroundColor Gray
    & $MSBuildPath @buildArgs
    
    if ($LASTEXITCODE -ne 0) {
        throw "Build failed with exit code $LASTEXITCODE"
    }
    
    Write-Host "OK Credential Provider built successfully!" -ForegroundColor Green
}
catch {
    Write-Host "ERROR Build failed: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}

# Build Test Application
Write-Host ""
Write-Host "Building Test Application..." -ForegroundColor Cyan

try {
    $testAppArgs = @(
        "OIDCCredentialProviderTestApp.vcxproj",
        "/p:Configuration=$Configuration",
        "/p:Platform=$Platform",
        "/v:minimal",
        "/nologo"
    )

    Write-Host "Using MSBuild: $MSBuildPath" -ForegroundColor Gray
    & $MSBuildPath @testAppArgs
    
    if ($LASTEXITCODE -ne 0) {
        throw "Test App build failed with exit code $LASTEXITCODE"
    }
    
    Write-Host "OK Test Application built successfully!" -ForegroundColor Green
}
catch {
    Write-Host "WARNING Test Application build failed: $($_.Exception.Message)" -ForegroundColor Yellow
    Write-Host "This is not critical for the credential provider functionality" -ForegroundColor Gray
}

# Build installer if requested
if ($BuildInstaller) {
    Write-Host ""
    Write-Host "Building WiX Installer..." -ForegroundColor Magenta
    
    # Verify dependencies
    if (-not (Test-DotNetSDK)) {
        Write-Host "ERROR .NET SDK is required for WiX installer builds!" -ForegroundColor Red
        exit 1
    }
    
    if (-not (Test-WixToolset)) {
        Write-Host "ERROR WiX Toolset required for installer builds!" -ForegroundColor Red
        exit 1
    }
    
    # Try MSBuild approach first, fallback to direct WiX if needed
    $installerProject = "OIDCCredentialProviderInstaller.vcxproj"
    $buildSuccess = $false
    
    if (Test-Path $installerProject) {
        Write-Host "Attempting MSBuild approach for installer..." -ForegroundColor Cyan
        try {
            $buildArgs = @(
                $installerProject
                "/p:Configuration=$Configuration"
                "/p:Platform=x64"
                "/verbosity:minimal"
            )
            
            Write-Host "Using MSBuild: $MSBuildPath" -ForegroundColor Gray
            & $MSBuildPath @buildArgs
            
            if ($LASTEXITCODE -eq 0) {
                Write-Host "OK WiX Installer built successfully via MSBuild!" -ForegroundColor Green
                $buildSuccess = $true
            }
        }
        catch {
            Write-Host "MSBuild approach failed, trying direct WiX..." -ForegroundColor Yellow
        }
    }
    
    # Fallback to direct WiX build if MSBuild failed
    if (-not $buildSuccess) {
        Write-Host "Using direct WiX build approach..." -ForegroundColor Cyan
        try {
            # Ensure output directory exists
            $installerOutputDir = "x64\$Configuration\OIDC Credential Provider - Installer"
            if (-not (Test-Path $installerOutputDir)) {
                New-Item -ItemType Directory -Path $installerOutputDir -Force | Out-Null
            }
            
            # Build with WiX directly using the root Product.wxs file
            $msiOutputPath = Join-Path $installerOutputDir "OIDCCredentialProvider.msi"
            $wixArgs = @(
                "build",
                "Product.wxs",
                "-arch", "x64",
                "-o", $msiOutputPath,
                "-d", "SourceDir=$PSScriptRoot",
                "-d", "Configuration=$Configuration"
            )
            
            Write-Host "Building installer with command: wix $($wixArgs -join ' ')" -ForegroundColor Gray
            & wix @wixArgs
            
            if ($LASTEXITCODE -eq 0) {
                Write-Host "OK WiX Installer built successfully via direct build!" -ForegroundColor Green
                $buildSuccess = $true
            } else {
                Write-Host "ERROR Direct WiX build failed with exit code $LASTEXITCODE" -ForegroundColor Red
            }
        }
        catch {
            Write-Host "ERROR Direct WiX build failed: $($_.Exception.Message)" -ForegroundColor Red
        }
    }
    
    # Check for the generated MSI file
    if ($buildSuccess) {
        $installerOutputDir = "x64\$Configuration\OIDC Credential Provider - Installer"
        $msiOutputPath = Join-Path $installerOutputDir "OIDCCredentialProvider.msi"
        
        if (Test-Path $msiOutputPath) {
            $msi = Get-Item $msiOutputPath
            $fileSizeMB = [math]::Round($msi.Length / 1MB, 2)
            Write-Host ""
            Write-Host "INSTALLER PACKAGE:" -ForegroundColor Magenta
            Write-Host "   Location: $($msi.FullName)" -ForegroundColor White
            Write-Host "   Size: $fileSizeMB MB" -ForegroundColor White
            Write-Host "   Install: msiexec /i `"$($msi.FullName)`"" -ForegroundColor White
        }
    } else {
        Write-Host "ERROR All installer build methods failed!" -ForegroundColor Red
        $BuildSuccess = $false
    }
}

Write-Host ""
Write-Host "Build Summary" -ForegroundColor Green
Write-Host "=============" -ForegroundColor Green

$credProviderPath = "x64\$Configuration\OIDC Credential Provider\OIDCCredentialProvider.dll"
if (Test-Path $credProviderPath) {
    $dllInfo = Get-Item $credProviderPath
    Write-Host "OK Credential Provider DLL built successfully!" -ForegroundColor Green
    Write-Host "   File: $($dllInfo.FullName)" -ForegroundColor Gray
    Write-Host "   Size: $([math]::Round($dllInfo.Length / 1KB, 2)) KB" -ForegroundColor Gray
    Write-Host "   Modified: $($dllInfo.LastWriteTime)" -ForegroundColor Gray
} else {
    Write-Host "ERROR Credential Provider DLL not found in expected location!" -ForegroundColor Red
    Write-Host "   Expected: $credProviderPath" -ForegroundColor Yellow
}

$testAppPath = "x64\$Configuration\OIDC Credential Provider - Test App\OIDCCredentialProviderTestApp.exe"
if (Test-Path $testAppPath) {
    $testAppInfo = Get-Item $testAppPath
    Write-Host "OK Test Application built successfully!" -ForegroundColor Green
    Write-Host "   File: $($testAppInfo.FullName)" -ForegroundColor Gray
    Write-Host "   Size: $([math]::Round($testAppInfo.Length / 1KB, 2)) KB" -ForegroundColor Gray
    Write-Host "   Modified: $($testAppInfo.LastWriteTime)" -ForegroundColor Gray
} else {
    Write-Host "NOTE Test Application not found (build may have failed)" -ForegroundColor Yellow
}

# Show installer information if it was built
if ($BuildInstaller) {
    $installerPath = "x64\$Configuration\OIDC Credential Provider - Installer\OIDCCredentialProvider.msi"
    if (Test-Path $installerPath) {
        $installerInfo = Get-Item $installerPath
        Write-Host "OK Installer Package built successfully!" -ForegroundColor Green
        Write-Host "   File: $($installerInfo.FullName)" -ForegroundColor Gray
        Write-Host "   Size: $([math]::Round($installerInfo.Length / 1KB, 2)) KB" -ForegroundColor Gray
        Write-Host "   Modified: $($installerInfo.LastWriteTime)" -ForegroundColor Gray
    } else {
        Write-Host "NOTE Installer Package not found (build may have failed)" -ForegroundColor Yellow
    }
}

Write-Host ""
Write-Host "OK Build completed successfully!" -ForegroundColor Green
