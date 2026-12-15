<#
  scrub_history.ps1 - remove NotesDev from every commit before going public.

  The files stay on your disk (NotesDev is in .gitignore). Only git's history
  changes: every commit is rewritten without NotesDev/, so the commit IDs
  change and GitHub needs a force-push.

      powershell -ExecutionPolicy Bypass -File "C:\Games\Ports\QuiverLauncher\Roms\PS1\thornberrys-recomp\tools\scrub_history.ps1"

  Steps (it asks before each one that changes anything):
    1. Checks the project is on master with nothing uncommitted
    2. Saves a full backup of the repository to C:\RecompDev\backups\
    3. Rewrites master without NotesDev/
    4. Verifies no commit still contains NotesDev/
    5. Drops the old copies from this repository
    6. Force-pushes master to GitHub (only if master there is what you last pushed)
#>
param(
    [string]$Project    = 'C:\Games\Ports\QuiverLauncher\Roms\PS1\thornberrys-recomp',
    [string]$RecompRoot = 'C:\RecompDev',
    [string]$Scrub      = 'NotesDev'
)
$ErrorActionPreference = 'Stop'
$LogDir = Join-Path $RecompRoot 'logs'
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$Log = Join-Path $LogDir ('scrub-history-' + $stamp + '.log')
$script:W = New-Object System.IO.StreamWriter($Log, $true, (New-Object System.Text.UTF8Encoding($false)))
$script:W.AutoFlush = $true

function Say([string]$m, [string]$c = 'Gray') { Write-Host $m -ForegroundColor $c; $script:W.WriteLine($m) }
function Stage([string]$n) { Say ''; Say ('=== ' + $n + ' ===') 'Cyan' }
function Close-Out([int]$code) { Say ('Log: ' + $Log) 'DarkGray'; $script:W.Close(); Read-Host 'Press Enter to close'; exit $code }
function Fail([string]$m) { Say ''; Say ('STOPPED: ' + $m) 'Red'; Say 'Tell Claude - the log is all it needs.' 'Yellow'; Close-Out 1 }
function Ask([string]$q) { $a = Read-Host ($q + ' [y/N]'); $script:W.WriteLine($q + ' [y/N] -> ' + $a); return ($a -match '^(y|yes)$') }
function Git-Run([string[]]$ArgList) {
    Say ('+ git ' + ($ArgList -join ' ')) 'DarkGray'
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    & git -C $Project @ArgList 2>&1 | ForEach-Object { $l = "$_"; Write-Host $l; $script:W.WriteLine($l) }
    $code = $LASTEXITCODE; $ErrorActionPreference = $prev
    return $code
}
function Git-Out([string[]]$ArgList) {
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $o = & git -C $Project @ArgList 2>$null
    $ErrorActionPreference = $prev
    if ($null -eq $o) { return @() }
    return @($o)
}
function Must([int]$code, [string]$what) { if ($code -ne 0) { Fail ($what + ' (git exit code ' + $code + ')') } }
function Paths-With-Scrub {
    return @(Git-Out @('log', '--branches', '--tags', '--name-only', '--format=') |
             Where-Object { $_ -like ($Scrub + '/*') } | Sort-Object -Unique)
}

# ------------------------------------------------------------------ 1. checks
Stage '1. Checking the project'
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Fail 'git is not on PATH.' }
if (-not (Test-Path -LiteralPath (Join-Path $Project '.git'))) { Fail ('No git repository at ' + $Project) }
$branch = (Git-Out @('rev-parse', '--abbrev-ref', 'HEAD')) -join ''
if ($branch -ne 'master') { Fail ('The project is on branch ' + $branch + ', expected master.') }
$dirty = Git-Out @('status', '--porcelain', '--untracked-files=no', '--ignore-submodules=dirty')
if ($dirty.Count -gt 0) {
    Say 'Uncommitted changes:' 'Yellow'; $dirty | ForEach-Object { Say ('  ' + $_) }
    Fail 'Commit everything first (setup_thornberrys.ps1 offers to), then run this again.'
}
$tracked = Git-Out @('ls-files', '--', $Scrub)
if ($tracked.Count -gt 0) { Fail ($Scrub + ' is still tracked in the current commit. Run publish_smashing.ps1 once (it untracks it), then this.') }
$found = Paths-With-Scrub
if ($found.Count -eq 0) { Say ('No commit contains ' + $Scrub + '/. Nothing to do.') 'Green'; Close-Out 0 }
Say ('Commits on master: ' + ((Git-Out @('rev-list', '--count', 'master')) -join ''))
Say ('Files to remove from history:')
$found | ForEach-Object { Say ('  ' + $_) 'Yellow' }
$remoteBefore = (Git-Out @('rev-parse', '--verify', '--quiet', 'refs/remotes/origin/master')) -join ''

# ------------------------------------------------------------------ 2. backup
Stage '2. Backup'
$BackupDir = Join-Path $RecompRoot 'backups'
New-Item -ItemType Directory -Force -Path $BackupDir | Out-Null
$Bundle = Join-Path $BackupDir ('SmashingRecomp-before-scrub-' + $stamp + '.bundle')
if (-not (Ask ('Save a full backup of the repository to ' + $Bundle + '?'))) { Fail 'No backup, no rewrite.' }
Must (Git-Run @('bundle', 'create', $Bundle, '--all')) 'git bundle create'
Say 'Backup saved. It stays on this PC only - never upload it (it still holds the notes).' 'Green'

# ----------------------------------------------------------------- 3. rewrite
Stage '3. Rewrite history without NotesDev'
if (-not (Ask ('Rewrite master so no commit contains ' + $Scrub + '/? (local only - nothing is pushed yet)'))) { Close-Out 0 }
$env:FILTER_BRANCH_SQUELCH_WARNING = '1'
$filter = 'git rm -r --cached --ignore-unmatch --quiet ' + $Scrub
Must (Git-Run @('filter-branch', '--force', '--index-filter', $filter, '--prune-empty', '--', 'master')) 'git filter-branch'

# ------------------------------------------------------------------ 4. verify
Stage '4. Verify'
$left = @(Git-Out @('log', 'master', '--name-only', '--format=') | Where-Object { $_ -like ($Scrub + '/*') })
if ($left.Count -gt 0) { Fail ('Some commits still contain ' + $Scrub + '/. The backup is at ' + $Bundle) }
Say ('No commit on master contains ' + $Scrub + '/ any more.') 'Green'
Say ('Commits on master now: ' + ((Git-Out @('rev-list', '--count', 'master')) -join ''))
$diff = Git-Out @('diff', '--stat', 'refs/original/refs/heads/master', 'master')
if ($diff.Count -gt 0) { Fail 'The latest files differ from before the rewrite, which should not happen. The backup is safe; tell Claude.' }
Say 'The current files are identical to before; only history changed.' 'Green'
if (Test-Path -LiteralPath (Join-Path $Project $Scrub)) { Say ('Your ' + $Scrub + ' folder is still on disk.') 'Green' }

# ------------------------------------------------------------------- 5. tidy
Stage '5. Drop the old copies from this repository'
Must (Git-Run @('update-ref', '-d', 'refs/original/refs/heads/master')) 'remove filter-branch backup ref'
Must (Git-Run @('reflog', 'expire', '--expire=now', '--all')) 'git reflog expire'
Must (Git-Run @('gc', '--prune=now', '--quiet')) 'git gc'

# ------------------------------------------------------------------- 6. push
Stage '6. Replace master on GitHub'
if (-not $remoteBefore) { Fail 'Could not find what master on GitHub was. Not pushing.' }
Say ('This replaces master on GitHub. It only goes through if GitHub still has the master you last pushed (' + $remoteBefore.Substring(0, 7) + ').')
if (-not (Ask 'Force-push the cleaned master to GitHub?')) {
    Say 'Not pushed. Run this later to push:' 'Yellow'
    Say ('  git -C "' + $Project + '" push --force-with-lease=master:' + $remoteBefore + ' origin master') 'Yellow'
    Close-Out 0
}
Must (Git-Run @('push', ('--force-with-lease=master:' + $remoteBefore), 'origin', 'master')) 'git push --force-with-lease'
Say 'Done. GitHub now has the cleaned history.' 'Green'
Close-Out 0
