@echo off
cd /d "%~dp0"
where git >nul 2>nul || (echo Install Git first:  winget install Git.Git & pause & exit /b 1)
where gh >nul 2>nul || (echo Install GitHub CLI first:  winget install GitHub.cli & pause & exit /b 1)
gh auth status >nul 2>nul || gh auth login --web --git-protocol https --scopes workflow
gh auth status >nul 2>nul || (echo Login failed. & pause & exit /b 1)
gh auth setup-git
if not exist .git git init -b main
for /f %%i in ('gh api user -q .login') do set GHUSER=%%i
for /f %%i in ('gh api user -q .id') do set GHID=%%i
git config user.name "%GHUSER%"
git config user.email "%GHID%+%GHUSER%@users.noreply.github.com"
git add -A
git commit -m "Dirt Town trainer"
git remote get-url origin >nul 2>nul && (git push -u origin main) || (gh repo create dirt-town-trainer --public --source=. --remote=origin --push)
if errorlevel 1 (echo Publish failed, see the message above. & pause & exit /b 1)
echo.
echo Done. The build takes a few minutes, then download the exe from the Releases page.
gh repo view --web
pause
