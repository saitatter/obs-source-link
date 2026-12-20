[CmdletBinding()]
param(
    [ValidateSet('x64')]
    [string] $Target = 'x64',
    [ValidateSet('Debug', 'RelWithDebInfo', 'Release', 'MinSizeRel')]
    [string] $Configuration = 'RelWithDebInfo'
)

$ErrorActionPreference = 'Stop'

if ( $DebugPreference -eq 'Continue' ) {
    $VerbosePreference = 'Continue'
    $InformationPreference = 'Continue'
}

if ( $env:CI -eq $null ) {
    throw "Package-Windows.ps1 requires CI environment"
}

if ( ! ( [System.Environment]::Is64BitOperatingSystem ) ) {
    throw "Packaging script requires a 64-bit system to build and run."
}

if ( $PSVersionTable.PSVersion -lt '7.2.0' ) {
    Write-Warning 'The packaging script requires PowerShell Core 7. Install or upgrade your PowerShell version: https://aka.ms/pscore6'
    exit 2
}

function Package {
    trap {
        Write-Error $_
        exit 2
    }

    $ScriptHome = $PSScriptRoot
    $ProjectRoot = Resolve-Path -Path "$PSScriptRoot/../.."
    $BuildSpecFile = "${ProjectRoot}/buildspec.json"

    $UtilityFunctions = Get-ChildItem -Path $PSScriptRoot/utils.pwsh/*.ps1 -Recurse

    foreach( $Utility in $UtilityFunctions ) {
        Write-Debug "Loading $($Utility.FullName)"
        . $Utility.FullName
    }

    $BuildSpec = Get-Content -Path ${BuildSpecFile} -Raw | ConvertFrom-Json
    $ProductName = $BuildSpec.name
    $ProductVersion = $BuildSpec.version

    $OutputName = "${ProductName}-${ProductVersion}-windows-${Target}"

    $RemoveArgs = @{
        ErrorAction = 'SilentlyContinue'
        Path = @(
            "${ProjectRoot}/release/${ProductName}-*-windows-*.zip"
            "${ProjectRoot}/release/${ProductName}-*-windows-*.exe"
        )
    }

    Remove-Item @RemoveArgs

    Log-Group "Archiving ${ProductName}..."
    $CompressArgs = @{
        Path = (Get-ChildItem -Path "${ProjectRoot}/release/${Configuration}" -Exclude "${OutputName}*.*")
        CompressionLevel = 'Optimal'
        DestinationPath = "${ProjectRoot}/release/${OutputName}.zip"
        Verbose = ($Env:CI -ne $null)
    }
    Compress-Archive -Force @CompressArgs
    Log-Group

    $Iscc = Get-Command iscc -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source
    if ( -not $Iscc ) {
        $DefaultIscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
        if ( Test-Path $DefaultIscc ) {
            $Iscc = $DefaultIscc
        }
    }

    if ( $Iscc ) {
        Log-Group "Building Windows installer for ${ProductName}..."
        $IssPath = "${ProjectRoot}/cmake/windows/installer.iss"
        $StageDir = "${ProjectRoot}/release/${Configuration}/${ProductName}"
        $DisplayName = if ( $BuildSpec.displayName ) { $BuildSpec.displayName } else { $ProductName }
        $Author = if ( $BuildSpec.author ) { $BuildSpec.author } else { $DisplayName }
        $Website = if ( $BuildSpec.website ) { $BuildSpec.website } else { "" }

        & $Iscc `
            "/DAppName=${DisplayName}" `
            "/DAppId=${ProductName}" `
            "/DAppVersion=${ProductVersion}" `
            "/DAppPublisher=${Author}" `
            "/DAppURL=${Website}" `
            "/DSourceDir=${StageDir}" `
            "/DLicenseFile=${ProjectRoot}/LICENSE" `
            "/DOutputDir=${ProjectRoot}/release" `
            "/DOutputBaseFilename=${OutputName}-Installer" `
            $IssPath

        if ( $LASTEXITCODE -ne 0 ) {
            throw "Inno Setup compiler failed with exit code ${LASTEXITCODE}"
        }
        Log-Group
    } else {
        Write-Warning "Inno Setup (ISCC.exe) not found; skipping Windows installer build."
    }
}

Package
