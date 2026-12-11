# render_marp.ps1
# Renders plugins/EuroVox/doc/COURSE.marp.md into PDF (default), HTML, PPTX, or all formats
# using @marp-team/marp-cli with --html and --allow-local-files enabled.
#
# Usage:
#   .\plugins\EuroVox\bin\render_marp.ps1
#   .\plugins\EuroVox\bin\render_marp.ps1 -Format html
#   .\plugins\EuroVox\bin\render_marp.ps1 -Format all -RefreshPreviews
#   .\plugins\EuroVox\bin\render_marp.ps1 -Format pdf -Output .\custom.pdf

[CmdletBinding()]
param(
    [ValidateSet("pdf", "html", "pptx", "all")]
    [string]$Format = "pdf",

    [string]$Output = "",

    [switch]$RefreshPreviews
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$PluginDir = Split-Path -Parent $PSScriptRoot
$RepoRoot  = Split-Path -Parent (Split-Path -Parent $PluginDir)
$DocDir    = Join-Path $PluginDir "doc"
$SkinsDir  = Join-Path $PluginDir "skins"
$ToolsDir  = Join-Path $PluginDir "tools"
$InputDeck = Join-Path $DocDir "COURSE.marp.md"
$DefaultStem = Join-Path $DocDir "EUROVOX COURSE.marp"

if (-not (Test-Path -LiteralPath $InputDeck)) {
    throw "Source MARP deck not found: $InputDeck"
}

function Resolve-PythonExe {
    param([string]$RootPath)
    $sdkPy = Join-Path $RootPath ".sdk-tools\zigenv\Scripts\python.exe"
    if (Test-Path -LiteralPath $sdkPy) {
        return $sdkPy
    }
    $pyCmd = Get-Command python -ErrorAction SilentlyContinue
    if ($null -ne $pyCmd) {
        return $pyCmd.Source
    }
    throw "Python executable not found (checked '$sdkPy' and 'python' on PATH)."
}

# 1. Ensure skin backgrounds and preview PNGs embedded by COURSE.marp.md exist
$skinBgs = @(
    (Join-Path $SkinsDir "bg_main.png"),
    (Join-Path $SkinsDir "bg_sculpt.png"),
    (Join-Path $SkinsDir "bg_setup.png")
)
$missingSkins = @($skinBgs | Where-Object { -not (Test-Path -LiteralPath $_) })

$previewPngs = @(
    (Join-Path $DocDir "main_preview.png"),
    (Join-Path $DocDir "sculpt_preview.png"),
    (Join-Path $DocDir "setup_preview.png")
)
$missingPreviews = @($previewPngs | Where-Object { -not (Test-Path -LiteralPath $_) })

if ($missingSkins.Count -gt 0) {
    $skinGen = Join-Path $ToolsDir "gen_eurovox_skin.py"
    if (-not (Test-Path -LiteralPath $skinGen)) {
        throw "Missing skin PNGs and generator not found: $skinGen"
    }
    $pyExe = Resolve-PythonExe -RootPath $RepoRoot
    Write-Host "Generating missing EuroVox skin PNGs via $skinGen..."
    & $pyExe $skinGen
    if ($LASTEXITCODE -ne 0) {
        throw "Skin generation failed with exit code $LASTEXITCODE"
    }
}

if ($RefreshPreviews -or ($missingPreviews.Count -gt 0)) {
    $previewGen = Join-Path $ToolsDir "render_doc_previews.py"
    if (-not (Test-Path -LiteralPath $previewGen)) {
        throw "Preview generator not found: $previewGen"
    }
    $pyExe = Resolve-PythonExe -RootPath $RepoRoot
    Write-Host "Rendering EuroVox UI previews via $previewGen..."
    & $pyExe $previewGen
    if ($LASTEXITCODE -ne 0) {
        throw "Preview rendering failed with exit code $LASTEXITCODE"
    }
}

# 2. Resolve target formats
$targetFormats = if ($Format -eq "all") {
    @("pdf", "html", "pptx")
} else {
    @($Format)
}

# 3. Auto-detect Chromium/Edge for PDF/PPTX export if CHROME_PATH is unset or invalid
$needsBrowser = ($targetFormats -contains "pdf") -or ($targetFormats -contains "pptx")
if ($needsBrowser) {
    $currentChrome = $env:CHROME_PATH
    if ([string]::IsNullOrWhiteSpace($currentChrome) -or (-not (Test-Path -LiteralPath $currentChrome))) {
        $browserCandidates = @(
            "C:\Program Files\Google\Chrome\Application\chrome.exe",
            "C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
            "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
            "C:\Program Files\Microsoft\Edge\Application\msedge.exe"
        )
        foreach ($candidate in $browserCandidates) {
            if (Test-Path -LiteralPath $candidate) {
                $env:CHROME_PATH = $candidate
                break
            }
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($env:CHROME_PATH)) {
        Write-Host "Using browser for headless export: $env:CHROME_PATH"
    } else {
        Write-Warning "No Chrome or Edge executable found for CHROME_PATH; Marp CLI will use its default lookup."
    }
}

# 4. Locate Marp CLI (global 'marp' or 'npx --yes @marp-team/marp-cli')
$marpCmd = Get-Command marp -ErrorAction SilentlyContinue
$npxCmd  = Get-Command npx  -ErrorAction SilentlyContinue

if ($null -eq $marpCmd -and $null -eq $npxCmd) {
    throw "Neither 'marp' nor 'npx' was found on PATH. Install Node.js or '@marp-team/marp-cli' first."
}

# 5. Render each requested format
foreach ($fmt in $targetFormats) {
    $flag = "--$fmt"

    if ([string]::IsNullOrWhiteSpace($Output)) {
        $targetOut = "$DefaultStem.$fmt"
    } elseif ($targetFormats.Count -eq 1) {
        $targetOut = $Output
    } else {
        $targetOut = [System.IO.Path]::ChangeExtension($Output, $fmt)
    }

    $outParent = Split-Path -Parent $targetOut
    if (-not [string]::IsNullOrWhiteSpace($outParent)) {
        New-Item -ItemType Directory -Force -Path $outParent | Out-Null
    }

    $cliArgs = @("--no-stdin", "--html", "--allow-local-files", $flag, $InputDeck, "-o", $targetOut)

    Write-Host "Rendering [$fmt] -> $targetOut"
    if ($null -ne $marpCmd) {
        & $marpCmd.Source @cliArgs
    } else {
        & $npxCmd.Source --yes "@marp-team/marp-cli" @cliArgs
    }

    if ($LASTEXITCODE -ne 0) {
        throw "Marp CLI failed while rendering '$fmt' (exit code $LASTEXITCODE)."
    }

    if (-not (Test-Path -LiteralPath $targetOut)) {
        throw "Expected output file was not created: $targetOut"
    }

    $item = Get-Item -LiteralPath $targetOut
    if ($item.Length -le 0) {
        throw "Rendered output file is empty: $targetOut"
    }

    $sizeKb = [Math]::Round($item.Length / 1024.0, 1)
    Write-Host ("Generated: {0} ({1} KB)" -f $item.FullName, $sizeKb)
}
