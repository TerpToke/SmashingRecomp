# GitHub issue forms

Move these three files to `.github/ISSUE_TEMPLATE/` in the repository root to
turn them on. GitHub then offers a **Bug report** form (version, disc check,
level, settings, PC) and an **Idea or request** form, and hides blank issues.

PowerShell, from the project folder:

    New-Item -ItemType Directory -Force .github\ISSUE_TEMPLATE | Out-Null
    Move-Item docs\github-issue-templates\*.yml .github\ISSUE_TEMPLATE\
