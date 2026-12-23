$ErrorActionPreference = 'Continue'
mkdir pictures | Out-Null
function Ends($title) { "--- $title"; foreach ($flow in 'Render', 'Capture') { Get-ChildItem "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\MMDevices\Audio\$flow" -ErrorAction SilentlyContinue | ForEach-Object { $p = Get-ItemProperty "$($_.PSPath)\Properties"; $s = Get-ItemProperty $_.PSPath; "$flow state=$($s.DeviceState) '$($p.'{a45c254e-df1c-4efd-8020-67d146a850e0},2')' ('$($p.'{b3f8fa53-0004-438e-9003-51a46e139bfc},6')')" } } }
Add-Type -Language CSharp -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] public class Enumerator {}
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IEnum { [PreserveSig] int EnumAudioEndpoints(int f, int m, out IntPtr c); [PreserveSig] int GetDefaultAudioEndpoint(int f, int r, out IDev d); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IDev { [PreserveSig] int Activate(ref Guid i, int c, IntPtr p, out IntPtr o); [PreserveSig] int OpenPropertyStore(int a, out IStore s); [PreserveSig] int GetId([MarshalAs(UnmanagedType.LPWStr)] out string id); }
[Guid("886d8eeb-8cf2-4446-8d02-cdba1dbdcf99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] public interface IStore { [PreserveSig] int GetCount(out int c); [PreserveSig] int GetAt(int i, out Key k); [PreserveSig] int GetValue(ref Key k, out Var v); }
public struct Key { public Guid g; public int p; } public struct Var { public short vt; public short a, b, c; public IntPtr p; public IntPtr q; }
public class Std { public static string Get(int flow, int role) { IDev d; if (((IEnum)new Enumerator()).GetDefaultAudioEndpoint(flow, role, out d) != 0) return "none"; IStore s; d.OpenPropertyStore(0, out s); var k = new Key { g = new Guid("a45c254e-df1c-4efd-8020-67d146a850e0"), p = 14 }; Var v; s.GetValue(ref k, out v); return Marshal.PtrToStringUni(v.p); } }
'@
function Standard($title) { "$title standard: speakers '$([Std]::Get(0,0))' / '$([Std]::Get(0,2))', microphone '$([Std]::Get(1,0))' / '$([Std]::Get(1,2))'" }
$env:PATH = "C:\mingw64\bin;$env:PATH"
Start-Service audiosrv, AudioEndpointBuilder; "audio: $((Get-Service audiosrv).Status)"
foreach ($root in 'HKLM:', 'HKCU:') { foreach ($sub in '', '\NonPackaged') { $k = "$root\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone$sub"
  "microphone $root$sub : $((Get-ItemProperty $k -ErrorAction SilentlyContinue).Value)"; if (-not (Test-Path $k)) { New-Item -Force $k | Out-Null }; Set-ItemProperty $k Value Allow } }
# another sound card first, so that there is a standard to keep
curl.exe -fsSL -o u.zip https://github.com/unitra-ai/Unitra.Mic.Driver/releases/download/v0.2.0/UnitraMic-signed-x64.zip; Expand-Archive u.zip other; $inf = (Get-ChildItem other -Recurse -Filter *.inf | Select-Object -First 1).FullName; $inf
$hw = (Select-String -Path $inf -Pattern '(?i)root\\[\w-]+' | Select-Object -First 1).Matches.Value; "hardware id $hw"
g++ -O2 -municode -static root.cpp -o root.exe -lsetupapi -lnewdev; ./root.exe $hw $inf; Start-Sleep 4; Ends 'another sound card'; Standard 'before'
New-Item -Force 'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Themes\Personalize' | Out-Null; Set-ItemProperty 'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Themes\Personalize' AppsUseLightTheme 0
$setup = (Get-Item setup/*.exe).FullName; $app = "$env:LOCALAPPDATA\Programs\Hoeen Sound Board"
$p = Start-Process $setup '/S' -PassThru; "installer: $($p.WaitForExit(60000)) $($p.ExitCode)"; Ends 'after a silent installation (no cable)'
Copy-Item real.py "$app\share\hoeen-soundboard\start.py"
python -m pip install -q sounddevice numpy 2>&1 | Out-Null
$env:REPO = "$pwd"; $w = Start-Process "$app\Sound Board.exe" -PassThru -RedirectStandardOutput out.txt -RedirectStandardError err.txt
"window: $($w.WaitForExit(110000)) $($w.ExitCode)"; Get-Content out.txt; Get-Content err.txt | Where-Object { $_ -and $_ -notmatch 'baselines|Baselines|Gdk-' } | Select-Object -First 20
Get-Content "$env:LOCALAPPDATA\hoeen-soundboard\virtual-microphone.log", "$env:LOCALAPPDATA\hoeen-soundboard\service.log"
Get-Content rec.txt -ErrorAction SilentlyContinue | Select-Object -Last 5
Ends 'after'; Standard 'after'
Get-Process | Where-Object MainWindowTitle | ForEach-Object { "window: $($_.ProcessName) '$($_.MainWindowTitle)'" }
Get-Content "$env:WINDIR\INF\setupapi.dev.log" | Select-String -Pattern 'vbaudio|vb-audio|sto:.*sign|signer|trust' | Select-Object -Last 25
