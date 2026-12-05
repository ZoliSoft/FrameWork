# Installs FrameWork-PC-Setup.exe silently into a scratch folder, checks the installed app, updates
# it over itself the way the app's updater does, and uninstalls it. Used by CI; on a test PC:
#   pwsh -File tools\windows\smoke-test.ps1 .\FrameWork-PC-Setup.exe
# It uses the current user's sign-in entries and Start menu, and removes FrameWork PC at the end:
# run it only where FrameWork PC is not installed.
param([Parameter(Mandatory = $true)] [string] $Setup)
$ErrorActionPreference = 'Stop'
$Setup = (Resolve-Path -LiteralPath $Setup).Path
$work = Join-Path ([IO.Path]::GetTempPath()) ('FrameWork test ' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$dir = Join-Path $work 'FrameWork PC'           # a space in the path, as under "Programs\FrameWork PC"
$config = Join-Path $work 'config'
$run = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'FrameWork PC.lnk'

function Step($text) { Write-Host "== $text" }
function Install($extra) {
    $log = Join-Path $work ('setup-' + [guid]::NewGuid().ToString('N').Substring(0, 6) + '.log')
    $arguments = "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /TASKS="""" /DIR=""$dir"" /LOG=""$log"" $extra"
    $process = Start-Process -FilePath $Setup -ArgumentList $arguments -Wait -PassThru
    if ($process.ExitCode -ne 0) { Get-Content -LiteralPath $log -ErrorAction SilentlyContinue; throw "Setup exited with $($process.ExitCode)" }
}
function RunValue($name) { (Get-ItemProperty -Path $run -Name $name -ErrorAction SilentlyContinue).$name }

New-Item -ItemType Directory -Path $work | Out-Null
Step 'Install'
Install ''
$current = Get-Content -LiteralPath (Join-Path $dir 'current.json') -Raw | ConvertFrom-Json
$python = $current.python
$app = $current.app
foreach ($path in $python, $current.pythonw, (Join-Path $app 'framework_gui.py'), (Join-Path $app 'frame-install.tar.gz'), (Join-Path $app 'native\framework_screens.exe'), (Join-Path $app 'native\openvr_api.dll'), (Join-Path $app 'native\input-r18\actions.json'), $shortcut) {
    if (-not (Test-Path -LiteralPath $path)) { throw "Missing after install: $path" }
}
if (-not (RunValue 'FrameWork PC companion')) { throw 'The companion is not started at sign-in' }
if (RunValue 'FrameWork PC') { throw 'The tray starts at sign-in although its task was not chosen' }
& $python -I -c "import sys; sys.path.insert(0, sys.argv[1]); import hostos; i = hostos.windows_install(); assert i and i['version'] == sys.argv[2], i; print('installed', i['version'])" $app $current.version
if ($LASTEXITCODE) { throw 'hostos does not recognise the install' }
& $python -I -c "import sys, tarfile; a = tarfile.open(sys.argv[1]); bad = [m.name for m in a if m.isfile() and (m.name.endswith(('.sh', '.py')) or a.extractfile(m).read(2) == b'#!') and bytes((13, 10)) in a.extractfile(m).read()]; assert not bad, bad" (Join-Path $app 'frame-install.tar.gz')
if ($LASTEXITCODE) { throw 'The Frame installer bundle contains Windows line endings' }

Step 'Companion service'
$env:XDG_CONFIG_HOME = $config
$companion = Start-Process -FilePath $python -ArgumentList '-I', ('"' + (Join-Path $app 'framework_pc.py') + '"') -PassThru -WindowStyle Hidden
try {
    $tokenFile = Join-Path $config 'framework-pc\token'
    for ($i = 0; $i -lt 60 -and -not (Test-Path -LiteralPath $tokenFile); $i++) { Start-Sleep -Milliseconds 500 }
    $token = (Get-Content -LiteralPath $tokenFile -Raw).Trim()
    $status = $null
    for ($i = 0; $i -lt 30 -and -not $status; $i++) {
        try { $status = Invoke-RestMethod -Uri 'http://127.0.0.1:47621/status' -Headers @{ Authorization = "Bearer $token" } }
        catch { Start-Sleep -Milliseconds 500 }
    }
    if (-not $status -or $status.platform -ne 'windows') { throw "The companion did not answer: $status" }
    Write-Host "companion $($status.version) on $($status.platform)"
} finally {
    if (-not $companion.HasExited) { $companion.Kill(); $companion.WaitForExit() }
}

Step 'Window'
$env:QT_QPA_PLATFORM = 'offscreen'
& $python -I -c "import sys; sys.path.insert(0, sys.argv[1]); import framework_gui; from PySide6.QtWidgets import QApplication; app = QApplication([]); w = framework_gui.Window(start_polling=False); print('window ok')" $app
if ($LASTEXITCODE) { throw 'The window did not open' }
Remove-Item Env:\QT_QPA_PLATFORM, Env:\XDG_CONFIG_HOME

Step 'Monitors helper'
# Not started by SteamVR (or with Monitors off) it exits at once with 0 or 2; a missing DLL
# fails before that, with a Windows status code.
$helper = Start-Process -FilePath (Join-Path $app 'native\framework_screens.exe') -PassThru -Wait -WindowStyle Hidden
if ($helper.ExitCode -notin 0, 2) { throw "The Monitors helper did not start (exit $($helper.ExitCode))" }

Step 'Update over the installed version (as the app updater runs it)'
Install '/UPDATE=1'
if (-not (Test-Path -LiteralPath (Join-Path $dir 'current.json'))) { throw 'current.json is gone after the update' }

Step 'Uninstall'
$uninstaller = Get-ChildItem -LiteralPath $dir -Filter 'unins*.exe' | Select-Object -First 1
Start-Process -FilePath $uninstaller.FullName -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait
# The uninstaller runs from a copy of itself and removes the folder after the first one ends.
for ($i = 0; $i -lt 120 -and (Test-Path -LiteralPath (Join-Path $dir 'versions')); $i++) { Start-Sleep -Milliseconds 500 }
foreach ($path in (Join-Path $dir 'versions'), (Join-Path $dir 'runtimes'), $shortcut) {
    if (Test-Path -LiteralPath $path) { throw "Left after uninstall: $path" }
}
if ((RunValue 'FrameWork PC companion') -or (RunValue 'FrameWork PC')) { throw 'Sign-in entries left after uninstall' }
if (Test-Path -LiteralPath 'HKCU:\Software\FrameWork PC') { throw 'Registry key left after uninstall' }
Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
Write-Host 'FrameWork PC installed, ran, updated and uninstalled.'
