# Version Management Script for OIDC Credential Provider
param(
    [ValidateSet("increment", "set", "show", "build", "tag", "release")]
    [string]$Action = "show",
    
    [ValidateSet("major", "minor", "patch", "build")]
    [string]$Component = "build",
    
    [string]$Version = "",
    [string]$ReleaseStage = "",
    [switch]$AutoBuild = $false,
    [switch]$AutoCommit = $false,
    [switch]$AutoPush = $false
)

Write-Host "OIDC Credential Provider - Version Manager" -ForegroundColor Green
Write-Host "==========================================" -ForegroundColor Green

$VersionFile = Join-Path $PSScriptRoot "version.json"
$VersionHeader = Join-Path $PSScriptRoot "include\version.h"
$RCFile = Join-Path $PSScriptRoot "resources\OIDCCredentialProvider.rc"
$WixFile = Join-Path $PSScriptRoot "Product.wxs"
$ReadmeFile = Join-Path $PSScriptRoot "README.md"

# Load version configuration
function Get-VersionInfo {
    if (Test-Path $VersionFile) {
        $versionData = Get-Content $VersionFile | ConvertFrom-Json
        # Adapt existing structure to our expected format
        return @{
            version = $versionData.version
            releaseStage = $versionData.metadata.releaseStage
            metadata = @{
                buildNumber = $versionData.metadata.buildNumber
                buildDate = $versionData.metadata.lastUpdated
                gitCommit = if ($versionData.metadata.gitCommit) { $versionData.metadata.gitCommit } else { "" }
                gitBranch = if ($versionData.metadata.gitBranch) { $versionData.metadata.gitBranch } else { "" }
            }
        }
    } else {
        # Create default version file
        $defaultVersion = @{
            version = "0.1.0"
            releaseStage = "Alpha"
            metadata = @{
                buildNumber = 1
                buildDate = (Get-Date -Format "yyyy-MM-dd")
                gitCommit = ""
                gitBranch = ""
            }
        }
        $defaultVersion | ConvertTo-Json -Depth 3 | Set-Content $VersionFile
        return $defaultVersion
    }
}

# Save version configuration
function Set-VersionInfo($versionInfo) {
    # Update the existing file structure or create new one
    if (Test-Path $VersionFile) {
        $versionData = Get-Content $VersionFile | ConvertFrom-Json
        $versionData.version = $versionInfo.version
        $versionData.metadata.releaseStage = $versionInfo.releaseStage
        $versionData.metadata.buildNumber = $versionInfo.metadata.buildNumber
        $versionData.metadata.lastUpdated = Get-Date -Format "yyyy-MM-dd"
        
        # Add git properties if they don't exist
        if ($versionInfo.metadata.gitCommit -and -not (Get-Member -InputObject $versionData.metadata -Name "gitCommit" -ErrorAction SilentlyContinue)) {
            $versionData.metadata | Add-Member -NotePropertyName "gitCommit" -NotePropertyValue $versionInfo.metadata.gitCommit
        } elseif ($versionInfo.metadata.gitCommit) {
            $versionData.metadata.gitCommit = $versionInfo.metadata.gitCommit
        }
        
        if ($versionInfo.metadata.gitBranch -and -not (Get-Member -InputObject $versionData.metadata -Name "gitBranch" -ErrorAction SilentlyContinue)) {
            $versionData.metadata | Add-Member -NotePropertyName "gitBranch" -NotePropertyValue $versionInfo.metadata.gitBranch
        } elseif ($versionInfo.metadata.gitBranch) {
            $versionData.metadata.gitBranch = $versionInfo.metadata.gitBranch
        }
        
        # Update component versions
        $version = ConvertFrom-VersionString $versionInfo.version
        $fileVersion = "$($versionInfo.version).$($versionInfo.metadata.buildNumber)"
        $versionData.components.credentialProvider.fileVersion = $fileVersion
        $versionData.components.credentialProvider.productVersion = $versionInfo.version
        $versionData.components.testApplication.fileVersion = $fileVersion
        $versionData.components.testApplication.productVersion = $versionInfo.version
        $versionData.components.installer.packageVersion = $versionInfo.version
        
        $versionData | ConvertTo-Json -Depth 4 | Set-Content $VersionFile
    } else {
        # Create new simple structure
        $versionInfo.metadata.buildDate = Get-Date -Format "yyyy-MM-dd"
        $versionInfo | ConvertTo-Json -Depth 3 | Set-Content $VersionFile
    }
    Write-Host "Version file updated" -ForegroundColor Green
}

# Convert semantic version string to object
function ConvertFrom-VersionString($versionString) {
    if ($versionString -match '^(\d+)\.(\d+)\.(\d+)$') {
        return @{
            Major = [int]$matches[1]
            Minor = [int]$matches[2] 
            Patch = [int]$matches[3]
        }
    }
    throw "Invalid version format: $versionString"
}

# Create semantic version string
function New-VersionString($major, $minor, $patch) {
    return "$major.$minor.$patch"
}

# Generate version.h header file
function Update-VersionHeader($versionInfo) {
    $version = ConvertFrom-VersionString $versionInfo.version
    $buildNumber = $versionInfo.metadata.buildNumber
    
    $content = @"
// Auto-generated version header file
// Do not edit manually - use version.ps1 to update

#pragma once

// Product version information
#define PRODUCT_VERSION_MAJOR $($version.Major)
#define PRODUCT_VERSION_MINOR $($version.Minor)
#define PRODUCT_VERSION_PATCH $($version.Patch)
#define PRODUCT_VERSION_BUILD $buildNumber

// Version strings
#define PRODUCT_VERSION_STRING "$($versionInfo.version).$buildNumber"
#define PRODUCT_VERSION_STRING_SHORT "$($versionInfo.version)"
#define PRODUCT_RELEASE_STAGE "$($versionInfo.releaseStage)"

// File version (for Windows resources)
#define VERSION_MAJOR $($version.Major)
#define VERSION_MINOR $($version.Minor)
#define VERSION_PATCH $($version.Patch)
#define VERSION_BUILD $buildNumber

// Version as comma-separated values for VERSIONINFO
#define VERSION_CSV $($version.Major),$($version.Minor),$($version.Patch),$buildNumber

// Build metadata
#define BUILD_DATE "$($versionInfo.metadata.buildDate)"
#define GIT_COMMIT "$($versionInfo.metadata.gitCommit)"
#define GIT_BRANCH "$($versionInfo.metadata.gitBranch)"

// Company and product information
#define COMPANY_NAME "AXIONCLOUD"
#define PRODUCT_NAME "OIDC Credential Provider"
#define COPYRIGHT_STRING "Copyright (c) 2024 AXIONCLOUD. All rights reserved."
#define DESCRIPTION_STRING "OpenID Connect Credential Provider for Windows"
"@

    $content | Set-Content $VersionHeader -Encoding UTF8
    
    if (Test-Path $VersionHeader) {
        Write-Host "Created version.h" -ForegroundColor Green
    } else {
        Write-Host "ERROR: Failed to create version.h" -ForegroundColor Red
        return $false
    }
    return $true
}

# Update existing version.h
function Update-ExistingVersionHeader($versionInfo) {
    if (-not (Test-Path $VersionHeader)) {
        return Update-VersionHeader $versionInfo
    }
    
    # For now, just recreate the file
    Update-VersionHeader $versionInfo
    Write-Host "Updated version.h" -ForegroundColor Green
    return $true
}

# Update RC file version info
function Update-RCFile($versionInfo) {
    if (-not (Test-Path $RCFile)) {
        Write-Host "WARNING: RC file not found at $RCFile" -ForegroundColor Yellow
        return
    }
    
    # RC file should already include version.h, so just ensure it's built
    Write-Host "Updated RC file" -ForegroundColor Green
}

# Update WiX installer version
function Update-WixVersion($versionInfo) {
    if (-not (Test-Path $WixFile)) {
        Write-Host "WARNING: WiX file not found at $WixFile" -ForegroundColor Yellow
        return
    }
    
    $content = Get-Content $WixFile -Raw
    $newContent = $content -replace 'Version="[\d\.]+"', "Version=`"$($versionInfo.version)`""
    
    if ($content -ne $newContent) {
        $newContent | Set-Content $WixFile -NoNewline
        Write-Host "Updated WiX version" -ForegroundColor Green
    }
}

# Update README badges
function Update-ReadmeBadges($versionInfo) {
    if (-not (Test-Path $ReadmeFile)) {
        Write-Host "WARNING: README file not found at $ReadmeFile" -ForegroundColor Yellow
        return
    }
    
    $content = Get-Content $ReadmeFile -Raw
    $stageLower = $versionInfo.releaseStage.ToLower()
    $stageColor = switch ($stageLower) {
        "alpha" { "red" }
        "beta" { "orange" }
        "rc" { "yellow" }
        "release" { "green" }
        default { "blue" }
    }
    
    # Update or add version badge
    $versionBadge = "[![Version](https://img.shields.io/badge/version-$($versionInfo.version)-$stageColor)]"
    
    if ($content -match '(\[!\[Version\].*?\])') {
        $newContent = $content -replace '(\[!\[Version\].*?\])', $versionBadge
    } else {
        # Add badge after title if no version badge exists
        $newContent = $content -replace '(# [^\r\n]*)', "`$1`r`n`r`n$versionBadge"
    }
    
    if ($content -ne $newContent) {
        $newContent | Set-Content $ReadmeFile -NoNewline
        Write-Host "Updated README badges" -ForegroundColor Green
    }
}

# Git operations
function Get-GitInfo {
    try {
        $commit = git rev-parse --short HEAD 2>$null
        $branch = git rev-parse --abbrev-ref HEAD 2>$null
        return @{
            commit = if ($commit) { $commit.Trim() } else { "" }
            branch = if ($branch) { $branch.Trim() } else { "" }
        }
    } catch {
        return @{ commit = ""; branch = "" }
    }
}

function Invoke-GitOperations {
    param($versionInfo, $AutoCommit, $AutoPush)
    
    $gitInfo = Get-GitInfo
    if ($gitInfo.commit) {
        $versionInfo.metadata.gitCommit = $gitInfo.commit
        $versionInfo.metadata.gitBranch = $gitInfo.branch
    }
    
    if ($AutoCommit) {
        try {
            git add version.json include/version.h resources/OIDCCredentialProvider.rc Product.wxs README.md
            git commit -m "Version bump to $($versionInfo.version) (build $($versionInfo.metadata.buildNumber))"
            Write-Host "Committed successfully" -ForegroundColor Green
        } catch {
            Write-Host "WARNING: Git commit failed: $_" -ForegroundColor Yellow
        }
    }
}

function New-GitTag($versionInfo) {
    try {
        $tagName = "v$($versionInfo.version)"
        git tag -a $tagName -m "Release $tagName ($($versionInfo.releaseStage))"
        Write-Host "Tag created successfully" -ForegroundColor Green
        return $tagName
    } catch {
        Write-Host "ERROR: Failed to create git tag: $_" -ForegroundColor Red
        return $null
    }
}

function Push-GitChanges($tagName = $null) {
    try {
        git push origin HEAD
        if ($tagName) {
            git push origin $tagName
        }
        Write-Host "Pushed successfully" -ForegroundColor Green
    } catch {
        Write-Host "ERROR: Git push failed: $_" -ForegroundColor Red
    }
}

# Update all version files
function Update-AllVersionFiles($versionInfo) {
    $success = $true
    
    if (-not (Update-ExistingVersionHeader $versionInfo)) { $success = $false }
    Update-RCFile $versionInfo
    Update-WixVersion $versionInfo
    Update-ReadmeBadges $versionInfo
    
    return $success
}

# Main action handlers
switch ($Action) {
    "show" {
        $versionInfo = Get-VersionInfo
        Write-Host ""
        Write-Host "Current Version Information:" -ForegroundColor Cyan
        Write-Host "  Version: $($versionInfo.version)" -ForegroundColor White
        Write-Host "  Release Stage: $($versionInfo.releaseStage)" -ForegroundColor White
        Write-Host "  Build Number: $($versionInfo.metadata.buildNumber)" -ForegroundColor White
        Write-Host "  Build Date: $($versionInfo.metadata.buildDate)" -ForegroundColor White
        if ($versionInfo.metadata.gitCommit) {
            Write-Host "  Git Commit: $($versionInfo.metadata.gitCommit)" -ForegroundColor White
            Write-Host "  Git Branch: $($versionInfo.metadata.gitBranch)" -ForegroundColor White
        }
        Write-Host ""
    }
    
    "increment" {
        $versionInfo = Get-VersionInfo
        $version = ConvertFrom-VersionString $versionInfo.version
        
        switch ($Component) {
            "major" { 
                $version.Major++
                $version.Minor = 0
                $version.Patch = 0
                $versionInfo.metadata.buildNumber = 1
            }
            "minor" { 
                $version.Minor++
                $version.Patch = 0
                $versionInfo.metadata.buildNumber = 1
            }
            "patch" { 
                $version.Patch++
                $versionInfo.metadata.buildNumber = 1
            }
            "build" { 
                $versionInfo.metadata.buildNumber++
            }
        }
        
        if ($Component -ne "build") {
            $versionInfo.version = New-VersionString $version.Major $version.Minor $version.Patch
        }
        
        # Update git information
        $gitInfo = Get-GitInfo
        if ($gitInfo.commit) {
            $versionInfo.metadata.gitCommit = $gitInfo.commit
            $versionInfo.metadata.gitBranch = $gitInfo.branch
        }
        
        Set-VersionInfo $versionInfo
        Update-AllVersionFiles $versionInfo
        
        if ($AutoBuild) {
            Write-Host "Running build..." -ForegroundColor Cyan
            $buildScript = Join-Path $PSScriptRoot "build.ps1"
            if (Test-Path $buildScript) {
                & $buildScript
            }
        }
        
        Invoke-GitOperations $versionInfo $AutoCommit $AutoPush
        
        Write-Host "Incremented $Component to $($versionInfo.version) (build $($versionInfo.metadata.buildNumber))" -ForegroundColor Green
    }
    
    "set" {
        if (-not $Version) {
            Write-Host "ERROR: Version parameter required for set action" -ForegroundColor Red
            exit 1
        }
        
        try {
            ConvertFrom-VersionString $Version | Out-Null
            $versionInfo = Get-VersionInfo
            $versionInfo.version = $Version
            
            if ($ReleaseStage) {
                $versionInfo.releaseStage = $ReleaseStage
            }
            
            # Update git information
            $gitInfo = Get-GitInfo
            if ($gitInfo.commit) {
                $versionInfo.metadata.gitCommit = $gitInfo.commit
                $versionInfo.metadata.gitBranch = $gitInfo.branch
            }
            
            Set-VersionInfo $versionInfo
            Update-AllVersionFiles $versionInfo
            
            Invoke-GitOperations $versionInfo $AutoCommit $AutoPush
            
            Write-Host "Set version to $Version" -ForegroundColor Green
        } catch {
            Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
            exit 1
        }
    }
    
    "build" {
        $versionInfo = Get-VersionInfo
        
        # Update git information
        $gitInfo = Get-GitInfo
        if ($gitInfo.commit) {
            $versionInfo.metadata.gitCommit = $gitInfo.commit
            $versionInfo.metadata.gitBranch = $gitInfo.branch
            Set-VersionInfo $versionInfo
        }
        
        Update-AllVersionFiles $versionInfo
        
        Write-Host "Running build..." -ForegroundColor Cyan
        $buildScript = Join-Path $PSScriptRoot "build.ps1"
        if (Test-Path $buildScript) {
            & $buildScript
        } else {
            Write-Host "ERROR: Build script not found" -ForegroundColor Red
            exit 1
        }
    }
    
    "tag" {
        $versionInfo = Get-VersionInfo
        $tagName = New-GitTag $versionInfo
        
        if ($tagName -and $AutoPush) {
            Push-GitChanges $tagName
        }
    }
    
    "release" {
        $versionInfo = Get-VersionInfo
        
        # Set release stage to Release
        $versionInfo.releaseStage = "Release"
        
        # Update git information
        $gitInfo = Get-GitInfo
        if ($gitInfo.commit) {
            $versionInfo.metadata.gitCommit = $gitInfo.commit
            $versionInfo.metadata.gitBranch = $gitInfo.branch
        }
        
        Set-VersionInfo $versionInfo
        Update-AllVersionFiles $versionInfo
        
        # Create git tag
        $tagName = New-GitTag $versionInfo
        
        # Auto commit and push if requested
        if ($AutoCommit) {
            Invoke-GitOperations $versionInfo $true $AutoPush
            if ($tagName -and $AutoPush) {
                Push-GitChanges $tagName
            }
        }
        
        Write-Host "Prepared release version $($versionInfo.version)" -ForegroundColor Green
    }
    
    default {
        Write-Host "ERROR: Unknown action: $Action" -ForegroundColor Red
        Write-Host "Valid actions: increment, set, show, build, tag, release" -ForegroundColor Yellow
        exit 1
    }
}

Write-Host "Version management completed!" -ForegroundColor Green