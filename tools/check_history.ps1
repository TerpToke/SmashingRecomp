<#
  check_history.ps1 - read-only check before making SmashingRecomp public.

  Making a repository public publishes its whole history, not just the
  current files. This lists every file path that ever appeared in any commit
  and flags the ones that must not be public: disc images, BIOS dumps, saves,
  build output, pipeline caches, dev notes. It changes nothing.

      powershell -ExecutionPolicy Bypass -File "C:\Games\Ports\QuiverLauncher\Roms\PS1\thornberrys-recomp\tools\check_history.ps1"
#>
param(
    [string]$Project    = 'C:\Games\Ports\QuiverLauncher\Roms\PS1\thornberrys-recomp',
    [string]$RecompRoot = 'C:\RecompDev'
)
$ErrorActionPreference = 'Stop'
$LogDir = Join-Path $RecompRoot 'logs'
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Log = Join-Path $LogDir ('check-history-{0}.log' -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
$w = New-Object System.IO.StreamWriter($Log, $true, (New-Object System.Text.UTF8Encoding($false)))
$w.AutoFlush = $true
function Say([string]$m, [string]$c = 'Gray') { Write-Host $m -ForegroundColor $c; $w.WriteLine($m) }

$prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
$commits = (& git -C $Project rev-list --all --count 2>$null) -join ''
$paths = @(& git -C $Project log --all --name-only --format= 2>$null | Where-Object { $_ -ne '' } | Sort-Object -Unique)
$big = @(& git -C $Project rev-list --all --objects 2>$null)
$ErrorActionPreference = $prev

Say ('Commits in history: ' + $commits + '   Distinct file paths ever committed: ' + $paths.Count) 'Cyan'

$bad = @($paths | Where-Object {
    $_ -match '(^|/)(disc|build|saves|dist|build-package|\.cache|NotesDev)/' -or
    $_ -match '(?i)\.(bin|cue|chd|iso|img|ecm|pbp|mcr|mcd|srm|sav|exe)$' -or
    $_ -match '(?i)scph|SLUS_011'
})
if ($bad.Count -eq 0) {
    Say 'CLEAN: nothing in the history is a disc, BIOS, save, build output, cache or dev note.' 'Green'
} else {
    Say ('FOUND ' + $bad.Count + ' path(s) in past commits that would become public:') 'Red'
    $bad | ForEach-Object { Say ('  ' + $_) 'Yellow' }
    Say 'Nothing was changed. Tell Claude - the log is all it needs.' 'Yellow'
}
Say ('Log: ' + $Log) 'DarkGray'
$w.Close()
Read-Host 'Press Enter to close'
