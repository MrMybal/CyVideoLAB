[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $BuildDirectory,
    [Parameter(Mandatory)] [string] $Engine,
    [Parameter(Mandatory)] [string] $EngineLicense,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [string] $PreviousManifest,
    [string] $DistributionRepository,
    [string] $VisualCppRuntimeDirectory,
    [string] $StagingDirectory,
    [switch] $OnlineSetup
)

$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$buildPath = (Resolve-Path -LiteralPath $BuildDirectory).Path
$enginePath = (Resolve-Path -LiteralPath $Engine).Path
$engineLicensePath = (Resolve-Path -LiteralPath $EngineLicense).Path
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
if (!(Test-Path -LiteralPath (Join-Path (Split-Path -Parent $enginePath) 'cyinstall-ui.exe') -PathType Leaf)) {
    throw 'The matching cyinstall-ui.exe must be beside cyinstall.exe.'
}

$cache = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $buildPath 'CMakeCache.txt')
if ($cache -notmatch '(?m)^CYVIDEOLAB_WINDOWS_RUNTIME_DIRS:STRING=.+$' -or
    $cache -notmatch '(?m)^CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES:PATH=.+$') {
    throw 'Configure the portable desktop build with its Windows runtime DLLs and notices.'
}
$project = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $projectRoot 'CMakeLists.txt')
if ($project -notmatch '(?m)^project\(CyVideoLab VERSION (\d+\.\d+\.\d+)\s') {
    throw 'Could not read the application version from CMakeLists.txt.'
}
$version = $Matches[1]
if ($cache -notmatch "(?m)^CMAKE_PROJECT_VERSION:STATIC=$([regex]::Escape($version))\r?$") {
    throw 'Reconfigure and rebuild CyVideoLab for the current release version.'
}
$manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $projectRoot '.cyinstaller/cyinstaller.json.in') | ConvertFrom-Json
if ($manifest.signing.mode -ne 'github') { throw 'This distribution requires explicit signing.mode: github.' }
if ($manifest.app.name -ne 'CyVideoLab' -or
    $manifest.install.default_dir -ne '{programs}/{app.name}' -or
    $manifest.install.allow_custom_dir -ne $true) {
    throw 'Keep the CyVideoLab product name, its user Programs parent and a selectable installation directory.'
}
$manifest.platforms.PSObject.Properties.Remove('linux')
$manifest.PSObject.Properties.Remove('linux_packages')
$manifest.portable.PSObject.Properties.Remove('linux')
$manifest.integration.shortcuts = @($manifest.integration.shortcuts | Where-Object {
    !$_.when -or $_.when.option -ne 'platform' -or $_.when.equals -eq 'win'
})
if ($DistributionRepository) {
    if ($DistributionRepository -notmatch '^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$') {
        throw 'The distribution repository must be in owner/repository form.'
    }
    $manifest.source.github = $DistributionRepository
}

function Invoke-Tool([string] $File, [string[]] $Arguments) {
    & $File @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path -Leaf $File) returned $LASTEXITCODE." }
}

if (!$StagingDirectory) { $StagingDirectory = Join-Path $projectRoot 'build/cyinstaller' }
$stageParent = New-Item -ItemType Directory -Force -Path $StagingDirectory
$stage = New-Item -ItemType Directory -Path (Join-Path $stageParent.FullName ([Guid]::NewGuid().ToString('N')))
try {
    $manifestDir = Join-Path $stage.FullName '.cyinstaller'
    $manifestPath = Join-Path $manifestDir 'cyinstaller.json'
    $assets = New-Item -ItemType Directory -Path (Join-Path $manifestDir 'assets')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'LICENSE') -Destination (Join-Path $assets.FullName 'LICENSE.txt')
    [IO.File]::WriteAllText($manifestPath, ($manifest | ConvertTo-Json -Depth 15))
    Invoke-Tool $enginePath @('manifest', 'validate', $manifestPath)

    $payload = Join-Path $stage.FullName 'payload'
    Invoke-Tool 'cmake' @('--install', $buildPath, '--config', 'Release', '--component', 'Desktop', '--prefix', $payload)
    $exe = Join-Path $payload $manifest.platforms.windows.main_executable
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Desktop executable missing from payload: $exe" }
    $notices = New-Item -ItemType Directory -Force -Path (Join-Path $payload 'LICENCES')
    Copy-Item -LiteralPath $engineLicensePath -Destination (Join-Path $notices.FullName 'CyInstaller-MIT.txt')
    $engineNotices = Join-Path (Split-Path -Parent $engineLicensePath) 'licenses'
    if (Test-Path -LiteralPath $engineNotices -PathType Container) {
        Copy-Item -LiteralPath $engineNotices -Destination (Join-Path $notices.FullName 'CyInstaller') -Recurse
    }
    $portableArguments = @()
    if ($manifest.portable.windows) {
        if (!$VisualCppRuntimeDirectory) { throw 'Pass VisualCppRuntimeDirectory with the redistributable x64 Microsoft.VC143.CRT DLLs for the autonomous portable package.' }
        $runtimePath = (Resolve-Path -LiteralPath $VisualCppRuntimeDirectory).Path
        foreach ($required in @('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')) {
            if (!(Test-Path -LiteralPath (Join-Path $runtimePath $required) -PathType Leaf)) { throw "Missing portable runtime: $required" }
        }
        $portablePayload = Join-Path $stage.FullName 'portable'
        Get-ChildItem -LiteralPath $runtimePath -Filter '*.dll' -File | Copy-Item -Destination (Join-Path $payload 'bin')
        Copy-Item -LiteralPath $payload -Destination $portablePayload -Recurse
        Get-ChildItem -LiteralPath $runtimePath -Filter '*.dll' -File | Copy-Item -Destination (Join-Path $portablePayload 'bin')
        $portableArguments = @('--portable-app-dir', $portablePayload)
    }
    $releaseArgs = @('release', '--manifest', $manifestPath, '--changelog', (Join-Path $projectRoot 'CHANGELOG.md'),
        '--app-dir', $payload, '--version', $version, '--platform', 'win-x64', '--out', $outputPath)
    $releaseArgs += $portableArguments
    if (!$OnlineSetup) { $releaseArgs += '--no-websetup' }
    if ($PreviousManifest) { $releaseArgs += @('--previous', (Resolve-Path -LiteralPath $PreviousManifest).Path) }
    Invoke-Tool $enginePath $releaseArgs
} finally {
    $stagePath = (Resolve-Path -LiteralPath $stage.FullName).Path
    if ($stagePath -eq $stage.FullName -and
        (Split-Path -Parent $stagePath) -eq $stageParent.FullName -and
        !(Get-ChildItem -LiteralPath $stagePath -Recurse -Force -Attributes ReparsePoint | Select-Object -First 1)) {
        Remove-Item -LiteralPath $stagePath -Recurse -Force
    }
}
