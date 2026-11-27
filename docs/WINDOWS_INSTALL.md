# FrameWork on Windows

The Windows companion can be tested from source. For this run, use
`FrameWork-PC-Windows-Source-Test-v1.1.1-beta.6.zip` and its matching
`.zip.sha256` file. The ZIP contains the tagged companion source and its shared resources.
The Windows setup executable, packaged upgrades, and Windows Monitors are still in development.

## Run a clean source test

Use a disposable Windows 10 or 11 x64 machine or user profile. Close any running FrameWork PC
window, tray or companion before testing. Install x64 Python 3.14, matching the interpreter used
in CI. For Frame pairing, also enable the Windows **OpenSSH Client** optional feature, then check
`ssh -V` from a new PowerShell window. A local startup test needs PowerShell and Python. Live
headset testing also needs SteamVR and a Frame. [Python on Windows](https://docs.python.org/3.14/using/windows.html) ·
[Microsoft OpenSSH setup](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_install_firstuse)

### Check the download and prepare a scratch copy

Place the ZIP and its checksum file together in Downloads. Run in PowerShell as the test user.

```powershell
$archive = Join-Path $env:USERPROFILE 'Downloads\FrameWork-PC-Windows-Source-Test-v1.1.1-beta.6.zip'
$expected = ((Get-Content -LiteralPath "$archive.sha256" -TotalCount 1) -split '\s+')[0]
$actual = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
if ($expected -notmatch '^[a-f0-9]{64}$' -or $actual -ne $expected) {
    throw 'Source ZIP checksum mismatch.'
}

$work = Join-Path $env:TEMP ('FrameWork-Windows-' + [guid]::NewGuid().ToString('N'))
Expand-Archive -LiteralPath $archive -DestinationPath $work
Set-Location -LiteralPath (Join-Path $work 'FrameWork')

py -3.14 -m venv .venv
if ($LASTEXITCODE -ne 0) { throw 'Python 3.14 could not create the test environment.' }
$python = (Resolve-Path -LiteralPath '.\.venv\Scripts\python.exe').Path
& $python -m pip install 'PySide6==6.12.*'
if ($LASTEXITCODE -ne 0) { throw 'The PySide6 install failed.' }
$env:XDG_CONFIG_HOME = Join-Path $work 'config'
```

This uses the PySide6 version series in Windows CI and puts FrameWork config and pairing files in
the scratch directory. Run the remaining commands in the same PowerShell session. [PowerShell
file hashes](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.utility/get-filehash)

### Start the companion and open the PC window

The PC window expects port 47621. If this port is already in use, identify the listener before
continuing.

```powershell
if (Get-NetTCPConnection -LocalPort 47621 -State Listen -ErrorAction SilentlyContinue) {
    throw 'TCP 47621 is already in use.'
}
$companion = Start-Process -FilePath $python -ArgumentList '-I', '.\pc\framework_pc.py' `
    -WorkingDirectory (Get-Location).Path -PassThru `
    -RedirectStandardOutput (Join-Path $work 'companion.stdout.log') `
    -RedirectStandardError (Join-Path $work 'companion.stderr.log')
```

After startup, check the companion from loopback and confirm the response says `windows`.
A first firewall prompt can be dismissed for this local test.

```powershell
$token = (Get-Content -LiteralPath (Join-Path $env:XDG_CONFIG_HOME 'framework-pc\token') -Raw).Trim()
Invoke-RestMethod -Uri 'http://127.0.0.1:47621/status' -Headers @{ Authorization = "Bearer $token" } |
    Select-Object version, platform
Remove-Variable token
& $python .\pc\framework_gui.py --window
```

If the token or endpoint is unavailable after a few seconds, check `companion.stderr.log` in
`$work`. Check that the Dashboard, Settings and Updates tabs open. To test the tray, close the
window and run `& $python .\pc\framework_gui.py`.

### Pair a test Frame

Use a test Frame with a compatible FrameWork build, Developer Mode and SSH enabled. Pairing
can replace the Frame's existing companion pairing. Use a disposable pairing or back up the
current Frame configuration and plan how to reconnect the original PC.

1. Put the Windows PC and Frame on the same trusted private network. From the PC window, go
   to **Settings → PC Companion → Frame Connection** and choose **Connect**.
2. Select the discovered Frame or enter its SSH address. Compare the SSH fingerprint shown by
   FrameWork with the Frame's own fingerprint. Approve the SteamOS pairing request or use
   **Use a Password** if SSH and a SteamOS password are set on the Frame.
3. Verify the Dashboard reaches the Frame, Systems previews load, and a test clipboard value
   or small file transfers in both directions. If the Frame can be reached over SSH but
   cannot reach the companion, check Windows Firewall for inbound TCP 47621 on the private
   profile. Scope any test rule to the Frame's address.
4. Close the test window and quit the test tray. In the same PowerShell session, stop the
   companion that this test started. Retain the scratch logs when reporting failures.

```powershell
if (-not $companion.HasExited) {
    $companion.Kill()
    $companion.WaitForExit()
}
Remove-Item Env:\XDG_CONFIG_HOME
```

Remove any test firewall rule and restore the original Frame pairing if it was replaced.
The source run does not install a Windows service registration, a Start menu entry, or a
display driver. Use the source test to report companion startup, pairing, or transfer results.

## Qualify the Windows installer when a candidate is available

Use the Windows executable and `SHA256SUMS` from the same release candidate. Verify the
executable with `Get-FileHash -Algorithm SHA256`. Record any SmartScreen prompt for the
unsigned package and continue only with an approved candidate whose hash matches.

| Check | Pass condition |
|---|---|
| Clean install on Windows 10 and 11 x64 | The installer bundles Python, Qt, the PC companion, Monitors and the Frame payload. The app launches from the Start menu and the tray, and the companion starts. |
| Privilege and startup | The installer explains elevation for optional system changes. The firewall rule is scoped to the private profile. Declining a rule or optional driver leaves the PC app usable. Start-at-sign-in follows the selected setting. |
| Pairing and headset install | Guided pairing works from a clean user profile. Authenticate the companion and verify the PC app can install the matching build on the Frame. |
| Updater and recovery | A previous Windows candidate offers the Windows package, preserves settings and pairing on update, and restores the previous working version after a controlled failed update. |
| Windows Monitors | Physical display capture, mixed-DPI input, layouts and recovery work while streaming. If the optional virtual driver is selected, exercise adding and removing displays and driver removal. |
| Uninstall and reinstall | The uninstaller removes FrameWork processes, shortcuts, sign-in entries, firewall rule and SteamVR registration. Optional driver removal is explicit. Settings and pairing are retained by default. |

Record the PC and Frame builds, Windows version, GPU and driver, the path exercised, and the
observed result. Record source smoke, installer operation, and in-headset results separately.
