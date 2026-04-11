# Creates (or checks out) a branch, stages all changes, commits if there is anything to commit, then pushes.
# For large updates (adds/deletes) you want on a new remote branch instead of pushing directly to main.
#
# Examples:
#   .\scripts\Push-UpdateBranch.ps1
#   .\scripts\Push-UpdateBranch.ps1 -BranchName "feature/bot-overhaul"
#   .\scripts\Push-UpdateBranch.ps1 -BranchName "update/rl-sdk" -Message "Sync RL inference and loader"
#
param(
    [string]$BranchName = "",
    [string]$Message = "Workspace sync: adds, updates, and removals"
)

$ErrorActionPreference = "Stop"
$root = Resolve-Path (Join-Path $PSScriptRoot "..")

Push-Location $root
try {
    if (-not $BranchName) {
        $BranchName = "update/repo-sync-{0}" -f (Get-Date -Format "yyyyMMdd-HHmm")
    }

    Write-Host "Repo: $root"
    Write-Host "Branch: $BranchName"
    Write-Host ""

    git rev-parse --verify "refs/heads/$BranchName" *> $null
    if ($LASTEXITCODE -eq 0) {
        Write-Host "Checking out existing local branch..."
        git checkout $BranchName
    }
    else {
        Write-Host "Creating new branch from current HEAD..."
        git checkout -b $BranchName
    }

    git add -A
    $staged = git diff --cached --name-only
    if ($staged) {
        Write-Host "Committing:"
        git status --short
        git commit -m $Message
    }
    else {
        Write-Host "No staged changes (working tree matches last commit on this branch)."
    }

    Write-Host ""
    Write-Host "Pushing to origin (sets upstream on first push)..."
    git push -u origin $BranchName

    Write-Host ""
    Write-Host "Done. On GitHub: compare & open a PR from $BranchName into main if needed."
}
finally {
    Pop-Location
}
