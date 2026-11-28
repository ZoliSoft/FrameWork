# Removes the Virtual Display Driver install-vdd.ps1 added (FrameWork PC's uninstaller runs this as
# administrator when asked to remove virtual monitor support):
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File remove-vdd.ps1
#
# It removes the driver's device and its package from Windows' driver store, the settings folder
# when install-vdd.ps1 created it, and the record in HKLM\SOFTWARE\FrameWork PC\VirtualMonitors.
# Only a driver FrameWork installed is removed: without that record, nothing changes.
# Exit codes: 0 removed (or nothing to remove), 1 failed.
$ErrorActionPreference = 'Stop'
$marker = 'HKLM:\SOFTWARE\FrameWork PC\VirtualMonitors'
try {
    if (-not (Test-Path -LiteralPath $marker)) { exit 0 }
    $record = Get-ItemProperty -LiteralPath $marker
    $pnputil = "$env:SystemRoot\System32\pnputil.exe"
    $devices = @(Get-PnpDevice -Class Display -ErrorAction SilentlyContinue | Where-Object { $_.HardwareID -contains 'Root\MttVDD' })
    $packages = @(Get-CimInstance Win32_PnPSignedDriver | Where-Object { $_.HardWareID -eq 'Root\MttVDD' } |
                  ForEach-Object { $_.InfName } | Where-Object { $_ -match '^oem\d+\.inf$' } | Sort-Object -Unique)
    foreach ($device in $devices) {
        & $pnputil /remove-device $device.InstanceId | Out-Null
        if ($LASTEXITCODE) { throw "pnputil could not remove $($device.InstanceId) ($LASTEXITCODE)" }
    }
    foreach ($package in $packages) {
        & $pnputil /delete-driver $package /uninstall /force | Out-Null
        if ($LASTEXITCODE) { throw "pnputil could not remove $package ($LASTEXITCODE)" }
    }
    if ($record.CreatedSettingsFolder -eq 1 -and $record.SettingsFolder -eq 'C:\VirtualDisplayDriver') {
        Remove-Item -LiteralPath $record.SettingsFolder -Recurse -Force -ErrorAction SilentlyContinue
    }
    Remove-Item -LiteralPath $marker -Force
    $parent = Get-Item -LiteralPath (Split-Path $marker) -ErrorAction SilentlyContinue
    if ($parent -and $parent.ValueCount -eq 0 -and $parent.SubKeyCount -eq 0) {
        Remove-Item -LiteralPath $parent.PSPath -Force -ErrorAction SilentlyContinue
    }
    exit 0
} catch {
    Write-Error $_
    exit 1
}
