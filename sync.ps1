<#
.SYNOPSIS
  Copies the development tree into this repository, then checks the result for private data.

.DESCRIPTION
  Mirrors <Project>\outputs\Source to source\ and <Project>\outputs\screenshots to screenshots\.
  Copies a fixed list of test scripts from <Project>\work to tools\, replacing machine-specific
  JUCE paths with %JUCE_DIR%. Never copies parameter dumps, reference captures, logs, binaries
  or third-party plugins. Exits with code 1 if the scrub check finds anything.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File sync.ps1 -Project ..\my-dev-folder
  powershell -ExecutionPolicy Bypass -File sync.ps1 -CheckOnly
#>
param(
    [string]$Project = (Join-Path $PSScriptRoot '..\morluto-rea-reverse-engineer-anything-reimagine'),
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot

# Test and measurement scripts that are safe to publish. Everything else in work\ stays private.
$tools = @(
    'check_phases.py', 'eqtest.py', 'probe.py', 'rack_table_qa.py', 'tablecompare.py',
    'rack_test.cpp', 'rack_test.cmd', 'tabprobe.cpp',
    'visrender\CMakeLists.txt', 'visrender\main.cpp', 'visrender\statetest.cpp', 'visrender\build.cmd'
)

function Copy-Mirror([string]$from, [string]$to, [string[]]$files) {
    if (-not (Test-Path $from)) { Write-Host "skip (missing): $from"; return }
    $rc = @($from, $to) + $files + @('/MIR', '/NFL', '/NDL', '/NJH', '/NJS', '/NP',
        '/XF', '*.npy', '*.bin', '*.wav', '*.log', '*.exe', '*.obj', '*.lib', '*.pdb', '*.vst3', 'Ableton-QA.md',
        '/XD', '__pycache__', 'b', 'build')
    & robocopy @rc | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed ($LASTEXITCODE): $from" }
    $global:LASTEXITCODE = 0
}

if (-not $CheckOnly) {
    $Project = (Resolve-Path $Project).Path
    Copy-Mirror (Join-Path $Project 'outputs\Source') (Join-Path $repo 'source') @('*.*')
    # Only each plugin's default editor screenshot, as screenshots\<Plugin>.png. QA renders stay local.
    $shotSrc = Join-Path $Project 'outputs\screenshots'
    $shotDst = Join-Path $repo 'screenshots'
    if (Test-Path $shotSrc) {
        New-Item -ItemType Directory -Force $shotDst | Out-Null
        Get-ChildItem $shotDst -File | Remove-Item -Force
        foreach ($d in Get-ChildItem $shotSrc -Directory) {
            $png = Join-Path $d.FullName 'default.png'
            if (Test-Path $png) { Copy-Item $png (Join-Path $shotDst "$($d.Name).png") -Force }
        }
    } else { Write-Host "skip (missing): $shotSrc" }

    $toolDir = Join-Path $repo 'tools'
    New-Item -ItemType Directory -Force $toolDir | Out-Null
    foreach ($name in $tools) {
        $src = Join-Path $Project "work\$name"
        if (-not (Test-Path $src)) { Write-Host "skip (missing): work\$name"; continue }
        $text = [IO.File]::ReadAllText($src)
        # Machine-specific JUCE checkout -> environment variable.
        $text = [regex]::Replace($text, '[A-Za-z]:[\\/]Users[\\/][^"\r\n]*?(?=[\\/]modules|")', '%JUCE_DIR%')
        New-Item -ItemType Directory -Force (Split-Path (Join-Path $toolDir $name)) | Out-Null
        [IO.File]::WriteAllText((Join-Path $toolDir $name), $text, (New-Object Text.UTF8Encoding $false))
    }
}

# ---- Scrub check -------------------------------------------------------------------------------
$problems = New-Object System.Collections.Generic.List[string]
$files = Get-ChildItem $repo -Recurse -File -Force | Where-Object { $_.FullName -notmatch '[\\/]\.git[\\/]' }

$blockedExt = '\.(npy|bin|wav|ogg|mp3|aif|aiff|flac|exe|dll|obj|lib|pdb|pyd|vst3|zip|phaseplant|multipass|snapheap|khs|ksch|kspa|ksh|log)$'
$userName = [regex]::Escape($env:USERNAME)
$patterns = @(
    @{ n = 'private path'; r = '[A-Za-z]:[\\/]+Users[\\/]+' },
    @{ n = 'user name';    r = "(?-i)\b$userName\b" },
    @{ n = 'email';        r = '[A-Za-z0-9._%+-]+@(?!users\.noreply\.github\.com)[A-Za-z0-9.-]+\.(com|net|org|io|dev|me)\b' },
    @{ n = 'GitHub token'; r = '\bgh[opsur]_[A-Za-z0-9]{20,}' },
    @{ n = 'API key';      r = '\b(sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}|AIza[0-9A-Za-z_-]{30,})' },
    @{ n = 'private key';  r = '-----BEGIN [A-Z ]*PRIVATE KEY-----' },
    @{ n = 'AppData path'; r = 'AppData[\\/](Local|Roaming)' }
)

foreach ($f in $files) {
    $rel = $f.FullName.Substring($repo.Length + 1)
    if ($rel -eq 'sync.ps1') { continue }   # this file holds the patterns themselves
    if ($f.Name -match $blockedExt) { $problems.Add("blocked file type: $rel"); continue }
    if ($f.Extension -eq '.txt' -and $f.Name -ne 'CMakeLists.txt') { $problems.Add("text dump: $rel"); continue }
    if ($f.Length -gt 5MB) { $problems.Add("large file ($([math]::Round($f.Length/1MB,1)) MB): $rel"); continue }
    if ($f.Extension -match '^\.(png|jpg|jpeg|gif|webp)$') { continue }
    $text = [IO.File]::ReadAllText($f.FullName)
    # Long numeric arrays are usually measured or copied data. Review their origin before publishing.
    if ([regex]::IsMatch($text, '(?:[-+]?(?:\d*\.)?\d+(?:[eE][-+]?\d+)?f?\s*,\s*){64,}')) { $problems.Add("numeric table: $rel") }
    if ([regex]::IsMatch($text, '[A-Za-z0-9+/]{200,}')) { $problems.Add("embedded blob: $rel") }
    foreach ($p in $patterns) {
        $m = [regex]::Match($text, $p.r, 'IgnoreCase')
        if ($m.Success) {
            $line = ($text.Substring(0, $m.Index) -split "`n").Count
            $problems.Add("$($p.n): ${rel}:$line")
        }
    }
}

if ($problems.Count) {
    Write-Host "SCRUB FAILED:" -ForegroundColor Red
    $problems | ForEach-Object { Write-Host "  $_" }
    exit 1
}
Write-Host "Scrub passed: $($files.Count) files checked."
