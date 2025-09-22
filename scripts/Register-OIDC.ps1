# OIDC Credential Provider Registration Script
# This script must be run as Administrator

Write-Host "OIDC Credential Provider Registration Script" -ForegroundColor Green
Write-Host "=============================================" -ForegroundColor Green

# Check if running as administrator
$currentUser = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($currentUser)
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

if (-not $isAdmin) {
    Write-Host "This script requires Administrator privileges." -ForegroundColor Yellow
    Write-Host "Attempting to restart with elevated permissions..." -ForegroundColor Cyan
    
    try {
        # Get the current script path
        $scriptPath = $MyInvocation.MyCommand.Path
        
        # Start elevated process
        Start-Process -FilePath "powershell.exe" -ArgumentList "-ExecutionPolicy Bypass", "-File", "`"$scriptPath`"" -Verb RunAs -Wait
        
        Write-Host "Registration completed in elevated window." -ForegroundColor Green
        Read-Host "Press Enter to exit"
        exit 0
    }
    catch {
        Write-Host "ERROR: Failed to elevate permissions!" -ForegroundColor Red
        Write-Host "Please manually run this script as Administrator:" -ForegroundColor Yellow
        Write-Host "1. Right-click PowerShell and select 'Run as Administrator'" -ForegroundColor White
        Write-Host "2. Navigate to the script directory and run: .\Register-OIDC.ps1" -ForegroundColor White
        Write-Host "Error details: $($_.Exception.Message)" -ForegroundColor Red
        Read-Host "Press Enter to exit"
        exit 1
    }
}

# Get the script directory
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$dllPath = Join-Path $scriptDir "OIDCCredentialProvider.dll"

Write-Host "Checking if DLL exists: $dllPath" -ForegroundColor Cyan

if (-not (Test-Path $dllPath)) {
    Write-Host "ERROR: DLL not found at: $dllPath" -ForegroundColor Red
    Write-Host "Please ensure this script is in the same directory as the DLL" -ForegroundColor Yellow
    Read-Host "Press Enter to exit"
    exit 1
}

Write-Host "DLL found. Proceeding with registration..." -ForegroundColor Green

try {
    # Register the DLL
    Write-Host "Registering OIDC Credential Provider..." -ForegroundColor Cyan
    $result = Start-Process -FilePath "regsvr32.exe" -ArgumentList "/s", "`"$dllPath`"" -Wait -PassThru
    
    if ($result.ExitCode -eq 0) {
        Write-Host "SUCCESS: OIDC Credential Provider registered successfully!" -ForegroundColor Green
        
        # Create registry configuration
        Write-Host "Creating registry configuration..." -ForegroundColor Cyan
        $regPath = "HKLM:\SOFTWARE\OIDCCredentialProvider\Configuration"
        
        if (-not (Test-Path $regPath)) {
            New-Item -Path $regPath -Force | Out-Null
            Write-Host "Created registry path: $regPath" -ForegroundColor Green
        }
        
        # Set default display name
        Set-ItemProperty -Path $regPath -Name "DisplayName" -Value "OIDC Authentication" -Type String
        Write-Host "Set default DisplayName: 'OIDC Authentication'" -ForegroundColor Green
        
        # Set default icon path (you can change this)
        $iconPath = Join-Path $scriptDir "oidc_provider.ico"
        if (Test-Path $iconPath) {
            Set-ItemProperty -Path $regPath -Name "IconPath" -Value $iconPath -Type String
            Write-Host "Set IconPath: $iconPath" -ForegroundColor Green
        } else {
            Write-Host "Warning: Icon file not found at $iconPath" -ForegroundColor Yellow
        }
        
        Write-Host ""
        Write-Host "INSTALLATION COMPLETE!" -ForegroundColor Green -BackgroundColor Black
        Write-Host "The OIDC Credential Provider should now appear on the Windows lock screen." -ForegroundColor Green
        Write-Host ""
        Write-Host "To customize the display name or icon:" -ForegroundColor Cyan
        Write-Host "1. Open Registry Editor (regedit)" -ForegroundColor White
        Write-Host "2. Navigate to: HKEY_LOCAL_MACHINE\SOFTWARE\OIDCCredentialProvider\Configuration" -ForegroundColor White
        Write-Host "3. Modify 'DisplayName' for custom text" -ForegroundColor White
        Write-Host "4. Modify 'IconPath' for custom icon (.ico file)" -ForegroundColor White
        Write-Host ""
        Write-Host "Lock your screen (Win+L) to see the new credential provider!" -ForegroundColor Yellow
        
    } else {
        Write-Host "ERROR: Failed to register DLL (Exit code: $($result.ExitCode))" -ForegroundColor Red
    }
} catch {
    Write-Host "ERROR: Failed to register DLL: $($_.Exception.Message)" -ForegroundColor Red
}

Write-Host ""
Read-Host "Press Enter to exit"