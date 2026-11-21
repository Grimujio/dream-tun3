param(
    [string]$KitDirectory = $PSScriptRoot,
    [string]$OutputDirectory = ''
)
$ErrorActionPreference = 'Stop'
$kitRoot = [System.IO.Path]::GetFullPath($KitDirectory)
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $kitRoot ('results-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid().ToString('N').Substring(0,6))
}
$resultRoot = [System.IO.Path]::GetFullPath($OutputDirectory)
if (Test-Path -LiteralPath $resultRoot) { throw 'Choose a new results directory; existing files are preserved.' }
$null = New-Item -ItemType Directory -Path $resultRoot
$report = [ordered]@{
    schema = 1
    started_utc = [DateTime]::UtcNow.ToString('o')
    automated_checks_passed = $false
    other_machine = $false
    human_full_audiovisual_passed = $false
    manual_representative_flow_passed = $false
    real_user_saves_used = $false
    checks = @()
}
function File-Hash([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}
function Text-Hash([string]$Value) {
    $algorithm = [System.Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($algorithm.ComputeHash([Text.Encoding]::UTF8.GetBytes($Value)))).Replace('-','').ToLowerInvariant() }
    finally { $algorithm.Dispose() }
}
function Quoted([string]$Value) {
    if ($Value.Contains('"') -or $Value.Contains("`n") -or $Value.Contains("`r")) { throw 'Invalid path argument' }
    return '"' + $Value + '"'
}
try {
    $kit = Get-Content -LiteralPath (Join-Path $kitRoot 'kit-manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $packageRoot = [System.IO.Path]::GetFullPath((Join-Path $kitRoot $kit.package_directory))
    if (-not $packageRoot.StartsWith($kitRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Package is outside acceptance kit' }
    $packageManifest = Join-Path $packageRoot 'package-manifest.json'
    if ((File-Hash $packageManifest) -ne $kit.package_manifest_sha256) { throw 'Package manifest differs from the selected candidate' }
    if ((File-Hash (Join-Path $kitRoot 'verify_windows_package.ps1')) -ne $kit.verifier_sha256) { throw 'Acceptance checker differs from its manifest' }
    $runner = Join-Path $kitRoot 'tunshi_windows_checks.exe'
    if ((File-Hash $runner) -ne $kit.test_runner_sha256) { throw 'Smoke driver differs from its manifest' }
    $content = Join-Path $packageRoot 'content'
    $manifest = Get-Content -LiteralPath $packageManifest -Raw -Encoding UTF8 | ConvertFrom-Json
    $checked = 0
    foreach ($entry in $manifest.files) {
        $path = [IO.Path]::GetFullPath((Join-Path $packageRoot $entry.path))
        if (-not $path.StartsWith($packageRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Package manifest path is outside package' }
        $item = Get-Item -LiteralPath $path
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Package contains a linked file' }
        if ($item.Length -ne $entry.bytes -or (File-Hash $path) -ne $entry.sha256) { throw ('Package file changed: ' + $entry.path) }
        ++$checked
    }
    $report.package_manifest_sha256 = File-Hash $packageManifest
    $report.package_files_verified = $checked
    $report.executable_sha256 = File-Hash (Join-Path $packageRoot 'tunshi_game.exe')
    $machineGuid = (Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Cryptography' -Name MachineGuid).MachineGuid
    $report.environment_sha256 = Text-Hash ([string]$machineGuid)
    $report.other_machine = $report.environment_sha256 -ne $kit.origin_environment_sha256
    $report.os_version = [Environment]::OSVersion.VersionString
    $report.os_64bit = [Environment]::Is64BitOperatingSystem
    $report.process_64bit = [Environment]::Is64BitProcess
    $report.powershell_version = $PSVersionTable.PSVersion.ToString()
    # No original machine name, user name, MachineGuid or AppData is recorded.
    $work = Join-Path $resultRoot 'empty-cwd'
    $null = New-Item -ItemType Directory -Path $work
    $oldPath = $env:PATH
    try {
        $env:PATH = (Join-Path $env:SystemRoot 'System32') + ';' + $env:SystemRoot
        $report.system_path_only = $true
        $saved = $null
        foreach ($mode in @('launch','records','audio','load')) {
            $modeRoot = Join-Path $resultRoot $mode
            $inputPath = if ($mode -eq 'launch') { Join-Path $packageRoot 'tunshi_game.exe' } else { $content }
            $arguments = @($mode, (Quoted $inputPath), (Quoted $modeRoot))
            if ($mode -eq 'load') {
                if (-not $saved -or -not (Test-Path -LiteralPath $saved)) { throw 'The isolated record check did not create a save' }
                $arguments += @(Quoted $saved)
            }
            $process = Start-Process -FilePath $runner -ArgumentList $arguments -WorkingDirectory $work -WindowStyle Hidden -PassThru
            if (-not $process.WaitForExit(45000)) {
                $null = $process.CloseMainWindow()
                if (-not $process.WaitForExit(2000)) { $process.Kill(); $process.WaitForExit() }
                throw ('Check timed out: ' + $mode)
            }
            $process.Refresh()
            $result = Get-Content -LiteralPath (Join-Path $modeRoot 'report.json') -Raw -Encoding UTF8 | ConvertFrom-Json
            if ($process.ExitCode -ne 0 -or -not $result.passed -or $result.real_user_saves_used) { throw ('Check failed: ' + $mode) }
            if ($mode -eq 'records') { $saved = Join-Path $modeRoot ($result.save_directory + '/slot1.json') }
            if ($mode -eq 'launch' -and -not $result.message_loop_verified) { throw 'Packaged client did not enter its message loop' }
            if ($mode -eq 'audio' -and (-not $result.device_available -or $result.device_played_samples -le 0 -or -not $result.pause_verified)) { throw 'Audio output or pause check failed' }
            if ($mode -eq 'load' -and -not $result.startup_checkpoint_loaded) { throw 'Isolated save startup failed' }
            # Keep the small host/device result; world-state dumps stay in mode reports.
            $report.checks += [ordered]@{ mode = $mode; passed = $true; report_sha256 = File-Hash (Join-Path $modeRoot 'report.json'); simulation_frames = $result.simulation_frames; device_played_samples = $result.device_played_samples }
        }
    } finally { $env:PATH = $oldPath }
    $report.automated_checks_passed = $true
    $report.status = if ($report.other_machine) { 'different_environment_automated_checks_passed_manual_flow_pending' } else { 'local_preparation_passed_not_other_machine' }
} catch {
    $report.error = $_.Exception.Message
    $report.status = 'failed'
} finally {
    $report.finished_utc = [DateTime]::UtcNow.ToString('o')
    $reportPath = Join-Path $resultRoot 'acceptance-result.json'
    $report | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $reportPath -Encoding UTF8
    Write-Host ('Report: ' + $reportPath)
    Write-Host ('Result: ' + $report.status)
}
if (-not $report.automated_checks_passed) { exit 1 }
