# OIDC Credential Provider Unregistration Script
# This script must be run as Administrator

Write-Host "OIDC Credential Provider Unregistration Script" -ForegroundColor Red
Write-Host "===============================================" -ForegroundColor Red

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
        
        Write-Host "Unregistration completed in elevated window." -ForegroundColor Green
        Read-Host "Press Enter to exit"
        exit 0
    }
    catch {
        Write-Host "ERROR: Failed to elevate permissions!" -ForegroundColor Red
        Write-Host "Please manually run this script as Administrator:" -ForegroundColor Yellow
        Write-Host "1. Right-click PowerShell and select 'Run as Administrator'" -ForegroundColor White
        Write-Host "2. Navigate to the script directory and run: .\Unregister-OIDC.ps1" -ForegroundColor White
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
    Write-Host "WARNING: DLL not found at: $dllPath" -ForegroundColor Yellow
    Write-Host "Proceeding with registry cleanup anyway..." -ForegroundColor Yellow
} else {
    Write-Host "DLL found. Proceeding with unregistration..." -ForegroundColor Yellow
    
    try {
        # Unregister the DLL
        Write-Host "Unregistering OIDC Credential Provider..." -ForegroundColor Cyan
        $result = Start-Process -FilePath "regsvr32.exe" -ArgumentList "/u", "/s", "`"$dllPath`"" -Wait -PassThru
        
        if ($result.ExitCode -eq 0) {
            Write-Host "SUCCESS: OIDC Credential Provider unregistered successfully!" -ForegroundColor Green
        } else {
            Write-Host "WARNING: Failed to unregister DLL (Exit code: $($result.ExitCode))" -ForegroundColor Yellow
        }
    } catch {
        Write-Host "WARNING: Failed to unregister DLL: $($_.Exception.Message)" -ForegroundColor Yellow
    }
}

# Remove registry configuration
Write-Host "Removing registry configuration..." -ForegroundColor Cyan
$regPath = "HKLM:\SOFTWARE\OIDCCredentialProvider"

try {
    if (Test-Path $regPath) {
        Remove-Item -Path $regPath -Recurse -Force
        Write-Host "SUCCESS: Registry configuration removed!" -ForegroundColor Green
    } else {
        Write-Host "Registry configuration not found (already removed)" -ForegroundColor Yellow
    }
} catch {
    Write-Host "WARNING: Failed to remove registry configuration: $($_.Exception.Message)" -ForegroundColor Yellow
}

Write-Host ""
Write-Host "UNINSTALLATION COMPLETE!" -ForegroundColor Green -BackgroundColor Black
Write-Host "The OIDC Credential Provider has been removed from Windows." -ForegroundColor Green
Write-Host ""

Read-Host "Press Enter to exit"