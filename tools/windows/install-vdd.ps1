# Installs Virtual Display Driver (VDD, MIT: github.com/VirtualDrivers/Virtual-Display-Driver), which
# gives FrameWork PC's Monitors its virtual monitors on Windows. FrameWork-PC-Setup.exe runs this as
# administrator, after one approval, only when "Install virtual monitor support" is ticked:
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File install-vdd.ps1 -Driver VDD.zip -NefCon nefconw.exe
#
# 1. Windows installs a driver without asking only from a publisher it trusts. VDD's driver is
#    signed by SignPath Foundation, so that one certificate is trusted for the install and taken
#    off again afterwards (unless this PC already trusted it). Its certificate authorities are
#    never added.
# 2. The driver's settings, C:\VirtualDisplayDriver\vdd_settings.xml (where VDD reads them): one
#    monitor to start with, at the sizes FrameWork offers (pc/screensctl.py VIRTUAL_MODES). VDD's
#    driver service may change the monitor count there, which FrameWork asks it to.
# 3. nefconw adds the driver's device (Root\MttVDD). Windows then adds its monitor to the
#    desktop; the setup takes it off again (framework_screens.exe --detach-virtual-all).
# 4. HKLM\SOFTWARE\FrameWork PC\VirtualMonitors records what was done, for remove-vdd.ps1.
# Exit codes: 0 installed, 1 failed (nothing is left trusted).
param([Parameter(Mandatory)][string]$Driver, [Parameter(Mandatory)][string]$NefCon)
$ErrorActionPreference = 'Stop'
$marker = 'HKLM:\SOFTWARE\FrameWork PC\VirtualMonitors'
$settings = 'C:\VirtualDisplayDriver'
$modes = @(@(1280, 720), @(1600, 900), @(1920, 1080), @(2560, 1440), @(3440, 1440), @(3840, 2160), @(720, 1280), @(900, 1600), @(1080, 1920), @(1440, 2560), @(1440, 3440), @(2160, 3840))
$rates = @(60, 90, 120)
$work = Join-Path $env:TEMP ('framework-vdd-' + [guid]::NewGuid())
$store = $null
$trusted = $null
$addedTrust = $false
try {
    New-Item -ItemType Directory -Path $work | Out-Null
    Expand-Archive -LiteralPath $Driver -DestinationPath $work
    $inf = Join-Path $work 'VirtualDisplayDriver\MttVDD.inf'
    $catalog = Join-Path $work 'VirtualDisplayDriver\mttvdd.cat'

    $certificates = New-Object System.Security.Cryptography.X509Certificates.X509Certificate2Collection
    $certificates.Import($catalog)
    $publisher = @($certificates | Where-Object {
        $authority = $_.Extensions | Where-Object { $_ -is [System.Security.Cryptography.X509Certificates.X509BasicConstraintsExtension] }
        $_.Subject -like '*CN=SignPath Foundation*' -and -not ($authority -and $authority.CertificateAuthority)
    })
    if ($publisher.Count -ne 1) { throw 'The driver is not signed by SignPath Foundation as expected' }
    $trusted = $publisher[0]
    $store = New-Object System.Security.Cryptography.X509Certificates.X509Store('TrustedPublisher', 'LocalMachine')
    $store.Open('ReadWrite')
    if (-not $store.Certificates.Find('FindByThumbprint', $trusted.Thumbprint, $false).Count) {
        $store.Add($trusted)
        $addedTrust = $true
    }

    $created = -not (Test-Path -LiteralPath $settings)
    New-Item -ItemType Directory -Path $settings -Force | Out-Null
    $file = Join-Path $settings 'vdd_settings.xml'
    if (Test-Path -LiteralPath $file) { Copy-Item -LiteralPath $file -Destination ($file + '.framework-before') -Force }
    $lines = @("<?xml version='1.0' encoding='utf-8'?>", '<!-- Written by FrameWork PC for its virtual monitors. -->', '<vdd_settings>',
               '    <monitors><count>1</count></monitors>', '    <gpu><friendlyname>default</friendlyname></gpu>', '    <global>')
    $lines += $rates | ForEach-Object { "        <g_refresh_rate>$_</g_refresh_rate>" }
    $lines += '    </global>', '    <resolutions>'
    $lines += $modes | ForEach-Object { "        <resolution><width>$($_[0])</width><height>$($_[1])</height><refresh_rate>60</refresh_rate></resolution>" }
    $lines += '    </resolutions>', '    <options>', '        <CustomEdid>false</CustomEdid>', '        <PreventSpoof>false</PreventSpoof>',
              '        <EdidCeaOverride>false</EdidCeaOverride>', '        <HardwareCursor>true</HardwareCursor>',
              '        <SDR10bit>false</SDR10bit>', '        <HDRPlus>false</HDRPlus>', '        <logging>false</logging>',
              '        <debuglogging>false</debuglogging>', '    </options>', '</vdd_settings>'
    [System.IO.File]::WriteAllLines($file, [string[]]$lines, (New-Object System.Text.UTF8Encoding($false)))
    # The driver runs as Local Service and saves the monitor count FrameWork asks for here.
    & "$env:SystemRoot\System32\icacls.exe" $settings /grant '*S-1-5-19:(OI)(CI)M' | Out-Null
    if ($LASTEXITCODE) { throw "icacls failed ($LASTEXITCODE)" }

    $process = Start-Process -FilePath $NefCon -ArgumentList @('install', "`"$inf`"", 'Root\MttVDD') -Wait -PassThru -WindowStyle Hidden
    if ($process.ExitCode -ne 0) { throw "nefconw failed ($($process.ExitCode))" }
    $device = Get-PnpDevice -Class Display -ErrorAction SilentlyContinue | Where-Object { $_.HardwareID -contains 'Root\MttVDD' }
    if (-not $device) { throw 'The virtual monitor driver did not appear' }

    New-Item -Path $marker -Force | Out-Null
    Set-ItemProperty -Path $marker -Name 'Driver' -Value 'Virtual Display Driver 24.12.24 (release 25.7.23)'
    Set-ItemProperty -Path $marker -Name 'SettingsFolder' -Value $settings
    Set-ItemProperty -Path $marker -Name 'CreatedSettingsFolder' -Value ([int]$created) -Type DWord
    exit 0
} catch {
    Write-Error $_
    exit 1
} finally {
    if ($store) {
        if ($addedTrust) { $store.Remove($trusted) }
        $store.Close()
    }
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
