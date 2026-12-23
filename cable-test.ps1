$ErrorActionPreference = 'Continue'
mkdir pictures, app\bin, app\share\vb-cable, other | Out-Null
Get-Service audiosrv, AudioEndpointBuilder | Format-Table Name, Status, StartType | Out-String
Start-Service audiosrv; Start-Sleep 1
function Ends($title) {
    "--- $title"
    foreach ($flow in 'Render', 'Capture') { Get-ChildItem "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\$flow" -ErrorAction SilentlyContinue | ForEach-Object {
        $p = Get-ItemProperty "$($_.PSPath)\Properties"; $s = Get-ItemProperty $_.PSPath
        "$flow state=$($s.DeviceState) '$($p.'{a45c254e-df1c-4efd-8020-67d146a850e0},2')' ('$($p.'{b3f8fa53-0004-438e-9003-51a46e139bfc},6')')" } }
}
Add-Type -Language CSharp -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] public class Enumerator {}
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IEnum { int EnumAudioEndpoints(int f, int m, out IntPtr c); int GetDefaultAudioEndpoint(int f, int r, out IDev d); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IDev { int Activate(ref Guid i, int c, IntPtr p, out IntPtr o); int OpenPropertyStore(int a, out IStore s); int GetId([MarshalAs(UnmanagedType.LPWStr)] out string id); }
[Guid("886d8eeb-8cf2-4446-8d02-cdba1dbdcf99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IStore { int GetCount(out int c); int GetAt(int i, out Key k); int GetValue(ref Key k, out Var v); }
public struct Key { public Guid g; public int p; } public struct Var { public short vt; public short a, b, c; public IntPtr p; public IntPtr q; }
public class Std { public static string Get(int flow, int role) { IDev d; if (((IEnum)new Enumerator()).GetDefaultAudioEndpoint(flow, role, out d) != 0) return "none"; IStore s; d.OpenPropertyStore(0, out s); var k = new Key { g = new Guid("a45c254e-df1c-4efd-8020-67d146a850e0"), p = 14 }; Var v; s.GetValue(ref k, out v); return Marshal.PtrToStringUni(v.p); } }
'@
function Standard($title) { "$title standard: speakers '$([Std]::Get(0,0))' / '$([Std]::Get(0,2))', microphone '$([Std]::Get(1,0))' / '$([Std]::Get(1,2))'" }
Ends 'before'; Standard 'before'
curl.exe -fsSL -o pack.zip https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip; (Get-FileHash pack.zip).Hash
Expand-Archive pack.zip app\share\vb-cable
Get-ChildItem app\share\vb-cable -Include *win10*, *.exe -Recurse | ForEach-Object { $g = Get-AuthenticodeSignature $_.FullName; "$($_.Name): $($g.Status) $($g.SignerCertificate.Subject)" }
# other speakers, so that there is a standard to keep
curl.exe -fsSL -o hifi.zip https://download.vb-audio.com/Download_CABLE/HiFiCableAsioBridgeSetup_v1007.zip; Expand-Archive hifi.zip other; Get-ChildItem other -Recurse | Select-Object -First 30 Name | Out-String
foreach ($f in Get-ChildItem app\share\vb-cable\*.cat, other\*.cat, other\*.exe) { $c = (Get-AuthenticodeSignature $f).SignerCertificate; if ($c -and $c.Subject -notmatch 'Microsoft') { $c | Export-Certificate -FilePath c.cer | Out-Null; Import-Certificate -FilePath c.cer -CertStoreLocation Cert:\LocalMachine\TrustedPublisher | Out-Null } }
$o = Get-ChildItem other -Recurse -Filter '*Setup*.exe' | Select-Object -First 1; if ($o) { $p = Start-Process $o.FullName '-i -h' -WorkingDirectory $o.DirectoryName -PassThru; "other setup ended: $($p.WaitForExit(60000)) $($p.ExitCode)" }
Start-Sleep 3; Ends 'other speakers'; Standard 'other'
$env:PATH = "C:\mingw64\bin;$env:PATH"; Push-Location build-aux\windows; (Get-Content virtual-microphone.rc) -notmatch 'ICON' | Set-Content v.rc
& windres '-DVERSION_NUMBERS=1,1,1' v.rc r.o; g++ -std=c++17 -O2 -municode -mwindows -fno-exceptions -fno-rtti -static virtual-microphone.cpp r.o -o ..\..\app\bin\virtual-microphone.exe -lole32 -luuid -lshell32 -ladvapi32; Pop-Location
$t = Get-Date; $p = Start-Process app\bin\virtual-microphone.exe -PassThru
$ended = $p.WaitForExit(90000); "virtual-microphone: ended $ended, code $($p.ExitCode), $([int]((Get-Date) - $t).TotalSeconds) s"
Get-Content "$env:LOCALAPPDATA\hoeen-soundboard\virtual-microphone.log"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing; $b = New-Object System.Drawing.Bitmap 1024, 768; [System.Drawing.Graphics]::FromImage($b).CopyFromScreen(0, 0, 0, 0, $b.Size); $b.Save("$pwd\pictures\after.png")
Ends 'after'; Standard 'after'
Get-ChildItem C:\Windows\Temp -Filter 'hoeen*' | Select-Object Name
$t = Get-Date; $p = Start-Process app\bin\virtual-microphone.exe -PassThru; "again: $($p.WaitForExit(30000)) $($p.ExitCode)"; Get-Content "$env:LOCALAPPDATA\hoeen-soundboard\virtual-microphone.log"
$p = Start-Process app\bin\virtual-microphone.exe '/remove' -PassThru; "remove: $($p.WaitForExit(60000)) $($p.ExitCode)"; Get-Content "$env:LOCALAPPDATA\hoeen-soundboard\virtual-microphone.log"; Start-Sleep 2; Ends 'removed'
