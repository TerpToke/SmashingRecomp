<#
  update_upstream.ps1 - bring RetroPortingToolKit's new work into Smashing.

  Smashing builds against its own forks of psxrecomp and recomp-ui, on the
  smashing-local branch of each. This script merges the original projects'
  master branches into those branches. It runs in two phases so nothing is
  published until you have built and played the result.

  PHASE 1 (default):
      powershell -ExecutionPolicy Bypass -File tools\update_upstream.ps1
    For psxrecomp, then recomp-ui:
    1. Checks the submodule is on smashing-local with no uncommitted changes
    2. Adds the 'upstream' remote if it is missing
    3. Fetches upstream master (asks first)
    4. Shows what is new and which files both sides changed
    5. Merges (asks first). On a conflict it stops and lists the files.
    6. psxrecomp only: brings its own submodules (shared cores) up to date
    Nothing is pushed. Then run setup_thornberrys.ps1 to build, and play.

  PHASE 2, once the build plays well:
      powershell -ExecutionPolicy Bypass -File tools\update_upstream.ps1 -Finish
    1. Pushes each smashing-local branch to your fork (asks first)
    2. Records the new submodule versions in Smashing and commits (asks first)
    3. Pushes Smashing (asks first)

  To back out of a merge that conflicted, in that submodule's folder:
      git merge --abort
  Every line of output is also written to C:\RecompDev\logs\.
#>
param(
    [switch]$Finish,
    [string]$Project    = 'C:\Games\Ports\QuiverLauncher\Roms\PS1\thornberrys-recomp',
    [string]$RecompRoot = 'C:\RecompDev'
)

$ErrorActionPreference = 'Stop'
$Repos = @(
    @{ Name = 'psxrecomp'; Upstream = 'https://github.com/RetroPortingToolKit/psxrecomp'; Nested = $true  },
    @{ Name = 'recomp-ui'; Upstream = 'https://github.com/RetroPortingToolKit/recomp-ui'; Nested = $false }
)
$UpBranch    = 'master'
$LocalBranch = 'smashing-local'

$LogDir = Join-Path $RecompRoot 'logs'
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null
$Log = Join-Path $LogDir ('update-upstream-{0}.log' -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
$script:W = New-Object System.IO.StreamWriter($Log, $true, (New-Object System.Text.UTF8Encoding($false)))
$script:W.AutoFlush = $true

function Say([string]$Msg, [string]$Color = 'Gray') {
    Write-Host $Msg -ForegroundColor $Color
    $script:W.WriteLine($Msg)
}
function Stage([string]$Name) { Say ''; Say ('=== ' + $Name + ' ===') 'Cyan' }
function Close-Out([int]$Code) {
    Say ('Log: ' + $Log) 'DarkGray'
    $script:W.Close()
    Read-Host 'Press Enter to close'
    exit $Code
}
function Fail([string]$Msg) {
    Say ''
    Say ('STOPPED: ' + $Msg) 'Red'
    Say 'Tell Claude - the log is all it needs.' 'Yellow'
    Close-Out 1
}
function Ask([string]$Question) {
    $a = Read-Host ($Question + ' [y/N]')
    $script:W.WriteLine($Question + ' [y/N] -> ' + $a)
    return ($a -match '^(y|yes)$')
}
# Run git, echo + log its output, return the exit code (never throws).
function Git-Run([string]$Dir, [string[]]$ArgList) {
    Say ('+ git ' + ($ArgList -join ' ')) 'DarkGray'
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    & git -C $Dir @ArgList 2>&1 | ForEach-Object { $l = "$_"; Write-Host $l; $script:W.WriteLine($l) }
    $code = $LASTEXITCODE
    $ErrorActionPreference = $prev
    return $code
}
# Run git quietly and return its stdout lines (for checks and counts).
function Git-Out([string]$Dir, [string[]]$ArgList) {
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $out = & git -C $Dir @ArgList 2>$null
    $ErrorActionPreference = $prev
    if ($null -eq $out) { return @() }
    return @($out)
}
function Must([int]$Code, [string]$What) {
    if ($Code -ne 0) { Fail ($What + ' (git exit code ' + $Code + ')') }
}

# Commit identity: the project's own settings first, then the global ones.
$gname = (Git-Out $Project @('config', 'user.name')) -join ''
$gmail = (Git-Out $Project @('config', 'user.email')) -join ''
$Ident = @()
if ($gname) { $Ident += @('-c', ('user.name=' + $gname)) }
if ($gmail) { $Ident += @('-c', ('user.email=' + $gmail)) }

if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Fail 'git is not on PATH.' }
if (-not (Test-Path -LiteralPath (Join-Path $Project '.gitmodules'))) { Fail ('No Smashing project at ' + $Project) }

function Check-Sub([hashtable]$Repo) {
    $dir = Join-Path $Project $Repo.Name
    if (-not (Test-Path -LiteralPath (Join-Path $dir '.git'))) { Fail ($Repo.Name + ' submodule is missing at ' + $dir) }
    $branch = (Git-Out $dir @('rev-parse', '--abbrev-ref', 'HEAD')) -join ''
    if ($branch -eq 'HEAD') {
        Fail ($Repo.Name + ' has an unfinished merge or is not on a branch. Finish or abort it first (git merge --abort).')
    }
    if ($branch -ne $LocalBranch) { Fail ($Repo.Name + ' is on branch ' + $branch + ', expected ' + $LocalBranch + '.') }
    if (Test-Path -LiteralPath (Join-Path (Join-Path $dir '.git') 'MERGE_HEAD')) {
        Fail ($Repo.Name + ' has an unfinished merge. Resolve it with Claude, or run git merge --abort in ' + $dir)
    }
    $dirty = Git-Out $dir @('status', '--porcelain', '--untracked-files=no', '--ignore-submodules=dirty')
    if ($dirty.Count -gt 0) {
        Say ($Repo.Name + ' has uncommitted changes:') 'Yellow'
        $dirty | ForEach-Object { Say ('  ' + $_) }
        Fail ('Commit or discard them first (setup_thornberrys.ps1 offers to commit them).')
    }
    return $dir
}

# ======================================================================= PHASE 2
if ($Finish) {
    foreach ($r in $Repos) {
        Stage ('Push ' + $r.Name + ' to your fork')
        $dir = Check-Sub $r
        [void](Git-Run $dir @('fetch', 'origin', $LocalBranch))
        $ahead = (Git-Out $dir @('rev-list', '--count', ('origin/' + $LocalBranch + '..' + $LocalBranch))) -join ''
        if ($ahead -eq '' ) { $ahead = 'unknown (no origin/' + $LocalBranch + ' yet)' }
        Say ($r.Name + ': ' + $ahead + ' commit(s) not on your fork yet.')
        if ($ahead -eq '0') { Say 'Nothing to push.' 'Green'; continue }
        if (Ask ('Push ' + $LocalBranch + ' to ' + ((Git-Out $dir @('remote', 'get-url', 'origin')) -join '') + '?')) {
            Must (Git-Run $dir @('push', 'origin', $LocalBranch)) ('git push (' + $r.Name + ')')
            Say 'Pushed.' 'Green'
        } else {
            Fail 'Smashing cannot record versions that are not on your fork, or clones would break. Stopping.'
        }
    }

    Stage 'Record the new versions in Smashing'
    Must (Git-Run $Project @('add', 'psxrecomp', 'recomp-ui')) 'git add'
    $staged = Git-Out $Project @('diff', '--cached', '--name-only')
    if ($staged.Count -eq 0) {
        Say 'Smashing already records these versions.' 'Green'
    } else {
        Say 'Staged for commit:'
        $staged | ForEach-Object { Say ('  ' + $_) }
        $other = @($staged | Where-Object { $_ -ne 'psxrecomp' -and $_ -ne 'recomp-ui' })
        if ($other.Count -gt 0) { Fail 'Other files were already staged. Commit or unstage them first so this commit stays clean.' }
        if (Ask 'Commit "Update psxrecomp and recomp-ui from upstream"?') {
            Must (Git-Run $Project ($Ident + @('commit', '-m', 'Update psxrecomp and recomp-ui from upstream'))) 'git commit'
        } else { Close-Out 0 }
    }

    $pbranch = (Git-Out $Project @('rev-parse', '--abbrev-ref', 'HEAD')) -join ''
    if (Ask ('Push Smashing (branch ' + $pbranch + ') to ' + ((Git-Out $Project @('remote', 'get-url', 'origin')) -join '') + '?')) {
        Must (Git-Run $Project @('push', 'origin', $pbranch)) 'git push (Smashing)'
        Say 'Smashing pushed. Update complete.' 'Green'
    }
    Close-Out 0
}

# ======================================================================= PHASE 1
$merged = @()
foreach ($r in $Repos) {
    Stage ('Update ' + $r.Name)
    $dir = Check-Sub $r

    $remotes = Git-Out $dir @('remote')
    if ($remotes -notcontains 'upstream') {
        Say ('Adding the upstream remote: ' + $r.Upstream)
        Must (Git-Run $dir @('remote', 'add', 'upstream', $r.Upstream)) 'git remote add upstream'
    } else {
        $u = (Git-Out $dir @('remote', 'get-url', 'upstream')) -join ''
        $uNorm = ($u.TrimEnd('/')) -replace '\.git$', ''
        if ($uNorm -ne $r.Upstream) {
            Say ('Note: upstream points to ' + $u + ' (expected ' + $r.Upstream + '). Using it as it is.') 'Yellow'
        }
    }

    if (-not (Ask ('Download the latest ' + $r.Name + ' changes from ' + $r.Upstream + ' (' + $UpBranch + ')?'))) {
        Say ('Skipped ' + $r.Name + '.') 'Yellow'
        continue
    }
    Must (Git-Run $dir @('fetch', 'upstream', $UpBranch)) ('git fetch upstream (' + $r.Name + ')')
    $up = 'upstream/' + $UpBranch

    $count = (Git-Out $dir @('rev-list', '--count', ($LocalBranch + '..' + $up))) -join ''
    if ($count -eq '0') { Say ($r.Name + ' is already up to date with upstream.') 'Green'; continue }
    Say ($count + ' new upstream commit(s). Most recent:')
    Git-Out $dir @('log', '--oneline', '--no-decorate', '-n', '15', ($LocalBranch + '..' + $up)) | ForEach-Object { Say ('  ' + $_) }

    $base = (Git-Out $dir @('merge-base', $LocalBranch, $up)) -join ''
    if ($base) {
        $ours   = Git-Out $dir @('diff', '--name-only', $base, $LocalBranch)
        $theirs = Git-Out $dir @('diff', '--name-only', $base, $up)
        $both   = @($ours | Where-Object { $theirs -contains $_ })
        if ($both.Count -gt 0) {
            Say ('Files changed on both sides (' + $both.Count + ') - conflicts can only happen here:') 'Yellow'
            $both | ForEach-Object { Say ('  ' + $_) }
        } else {
            Say 'No file was changed on both sides, so this should merge cleanly.' 'Green'
        }
    }

    if (-not (Ask ('Merge ' + $up + ' into ' + $LocalBranch + '? (local only - nothing is pushed)'))) {
        Say ('Skipped merging ' + $r.Name + '.') 'Yellow'
        continue
    }
    $code = Git-Run $dir ($Ident + @('merge', '--no-ff', '--no-edit', $up))
    if ($code -ne 0) {
        $conf = Git-Out $dir @('diff', '--name-only', '--diff-filter=U')
        Say ''
        Say ($r.Name + ': the merge stopped on conflicts in ' + $conf.Count + ' file(s):') 'Red'
        $conf | ForEach-Object { Say ('  ' + $_) }
        Say 'Nothing is lost: your branch and upstream are both intact.' 'Yellow'
        Say 'Next: tell Claude (this log is enough), or back out with:' 'Yellow'
        Say ('  git -C "' + $dir + '" merge --abort') 'Yellow'
        if ($r.Name -eq 'psxrecomp') { Say 'recomp-ui was not touched; run this script again after psxrecomp is resolved.' 'Yellow' }
        Close-Out 2
    }
    Say ($r.Name + ' merged.') 'Green'
    $merged += $r.Name

    if ($r.Nested) {
        Stage ($r.Name + ': its own submodules (shared cores)')
        if (Ask 'Bring psxrecomp''s submodules to the versions upstream now uses? (downloads from github.com/mstan and RetroPortingToolKit)') {
            Must (Git-Run $dir @('submodule', 'sync', '--recursive')) 'git submodule sync'
            Must (Git-Run $dir @('submodule', 'update', '--init', '--recursive')) 'git submodule update'
        } else {
            Say 'Skipped. The build may fail or misbehave until this is done.' 'Yellow'
        }
    }
}

Stage 'Done'
if ($merged.Count -eq 0) {
    Say 'Nothing was merged.' 'Green'
} else {
    Say ('Merged locally: ' + ($merged -join ', ')) 'Green'
    Say 'Next:' 'Cyan'
    Say '  1. Close the game, run setup_thornberrys.ps1, and play a level or two.'
    Say '  2. If it plays well, publish the update:'
    Say '       powershell -ExecutionPolicy Bypass -File tools\update_upstream.ps1 -Finish'
    Say '  If it does not, tell Claude before pushing anything.'
}
Close-Out 0
