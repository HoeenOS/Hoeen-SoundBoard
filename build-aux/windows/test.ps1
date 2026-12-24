# On a real Windows (GitHub's): installs the setup found in the first folder with the virtual microphone, starts the
# window, plays, updates, uninstalls. Pictures of the screen go to the second folder.
param([string]$Folder, [string]$Pictures)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Pictures | Out-Null
$Pictures = (Resolve-Path $Pictures).Path
$setup = (Get-Item "$Folder/*-setup.exe").FullName
$app = "$env:LOCALAPPDATA\Programs\Hoeen Sound Board"
$script:failed = 0

function Check($ok, $what) {
    if ($ok) { Write-Host "PASS $what" } else { Write-Host "FAIL $what"; $script:failed++ }
}
function Picture($name) {
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $all = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $picture = New-Object System.Drawing.Bitmap $all.Width, $all.Height
    [System.Drawing.Graphics]::FromImage($picture).CopyFromScreen($all.Location, [System.Drawing.Point]::Empty, $all.Size)
    $picture.Save("$Pictures\$name.png")
}
function Window { Get-Process 'Sound Board' -ErrorAction SilentlyContinue | Where-Object MainWindowHandle -ne 0 }
function Service { Get-Process 'hoeen-soundboard-service' -ErrorAction SilentlyContinue }
# (Start-Process -Wait also waits for what the program starts: for the window that the update opens again)
function Run($file, $arguments) {
    $process = Start-Process $file $arguments -PassThru
    if (-not $process.WaitForExit(60000)) { Write-Host "FAIL $file $arguments does not end"; $script:failed++ }
    return $process.ExitCode
}
function Until($what) { foreach ($i in 1..80) { if (& $what) { return $true }; Start-Sleep -Milliseconds 250 }; return $false }

$music = "$([Environment]::GetFolderPath('MyMusic'))\Soundboard"
New-Item -ItemType Directory -Force $music | Out-Null
Copy-Item "$env:WINDIR\Media\Alarm01.wav" "$music\Alarm.wav"

Start-Service audiosrv
Run $setup '/S /CABLE' | Out-Null
Check (Test-Path "$app\Sound Board.exe") 'installed'
$ends = Get-ChildItem 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\Capture' -ErrorAction SilentlyContinue | ForEach-Object {
    $of = Get-ItemProperty "$($_.PSPath)\Properties"
    "$($of.'{a45c254e-df1c-4efd-8020-67d146a850e0},2') ($($of.'{b3f8fa53-0004-438e-9003-51a46e139bfc},6'))" }
Check ($ends -contains 'Hoeen Virtual Mic (VB-Audio Virtual Cable)') "the virtual microphone: $ends"
Get-Content "$env:LOCALAPPDATA\hoeen-soundboard\virtual-microphone.log" | Write-Host
Start-Process "$app\Sound Board.exe" -RedirectStandardError "$Pictures\window.txt"
Check (Until { Window }) 'the window opens'
Start-Sleep 4
Picture '1-window'
Check ([bool](Service)) 'the service runs'
$played = Run "$app\Sound Board.exe" '--play Alarm'
Check ($played -eq 0) "--play: $played"
Start-Sleep 1
Picture '2-play'
$old = (Service).Id
Run $setup '/S /UPDATE' | Out-Null
Check (Until { (Service) -and (Service).Id -ne $old }) 'the update starts another service'
Check (Until { Window }) 'and the window again'
Start-Sleep 3
Picture '3-updated'
Get-Content "$env:LOCALAPPDATA\hoeen-soundboard\service.log" | Write-Host
Run "$app\Uninstall.exe" '/S' | Out-Null
Check (Until { -not (Test-Path "$app\bin") -and -not (Service) }) 'uninstalled'
Check (Test-Path "$music\Alarm.wav") 'the sounds stay'
Get-Content "$Pictures\window.txt" | Write-Host
exit $script:failed
