# ゲームを起動してキーを送り、画面を撮る(visual-polish スキル)。使い方は SKILL.md の「撮影の道具」。
param(
    [Parameter(Mandatory = $true)][string]$OutDir,
    [string]$Name = "shot",
    [string]$Steps = "",
    [double]$WaitSec = 4,
    [string]$Dungeon = "",
    [string]$ExtraArgs = "",
    [string]$Config = "Debug"
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..\..")).Path
$exe  = Join-Path $root "x64\$Config\Game.exe"
$list = Join-Path $root "Game\Assets\MagicDungeon\Dungeons\DungeonList.json"
if (-not (Test-Path $exe)) { throw "Game.exe が無い: $exe" }

Add-Type -AssemblyName System.Drawing
if (-not ("VisualPolish.Win" -as [type])) {
    Add-Type -Namespace VisualPolish -Name Win -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
[DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
[DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
public struct RECT { public int L, T, R, B; }
public struct POINT { public int X, Y; }
"@
}

$vks = @{ SPACE = 0x20; ESC = 0x1B; TAB = 0x09; ENTER = 0x0D; LEFT = 0x25; UP = 0x26; RIGHT = 0x27; DOWN = 0x28; F1 = 0x70 }
foreach ($c in [char[]]"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") { $vks["$c"] = [int]$c }

# 手順は起動する前に全部読む(書き間違いで、ゲームを起動したまま止まらないように)
$plan = @()
foreach ($step in ($Steps.Split(",") | Where-Object { $_.Trim() -ne "" })) {
    if ($step.Trim() -notmatch '^(\w+)(?:\*(\d+))?:([\d.]+)(n?)(?::(\d+))?$') { throw "手順の書式が違う: $step" }
    $key = $Matches[1].ToUpper()
    if (-not $vks.ContainsKey($key)) { throw "知らないキー: $key" }
    $plan += [pscustomobject]@{
        Key   = $key
        Burst = $(if ($Matches[2]) { [int]$Matches[2] } else { 0 })
        Wait  = [double]$Matches[3]
        Shot  = ($Matches[4] -ne "n")
        Hold  = $(if ($Matches[5]) { [int]$Matches[5] } else { 80 })
    }
}

$script:frames = New-Object System.Collections.ArrayList
$clock = [Diagnostics.Stopwatch]::StartNew()

function Get-GameWindow { $script:game.Refresh(); return $script:game.MainWindowHandle }

function Set-GameForeground {
    $h = Get-GameWindow
    for ($i = 0; $i -lt 10; $i++) {
        if ([VisualPolish.Win]::GetForegroundWindow() -eq $h) { return $true }
        (New-Object -ComObject WScript.Shell).AppActivate($script:game.Id) | Out-Null
        [VisualPolish.Win]::SetForegroundWindow($h) | Out-Null
        Start-Sleep -Milliseconds 200
    }
    return ([VisualPolish.Win]::GetForegroundWindow() -eq $h)
}

function Send-GameKey([int]$vk, [int]$hold) {
    if (-not (Set-GameForeground)) { Write-Warning "ゲームが前面にならないので、キー $vk を送らなかった"; return }
    $scan = [byte][VisualPolish.Win]::MapVirtualKey($vk, 0)
    [VisualPolish.Win]::keybd_event([byte]$vk, $scan, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds $hold
    [VisualPolish.Win]::keybd_event([byte]$vk, $scan, 2, [UIntPtr]::Zero)
}

function Add-Frame([string]$label) {
    $h = Get-GameWindow
    $r = New-Object VisualPolish.Win+RECT; [VisualPolish.Win]::GetClientRect($h, [ref]$r) | Out-Null
    $p = New-Object VisualPolish.Win+POINT; [VisualPolish.Win]::ClientToScreen($h, [ref]$p) | Out-Null
    $bmp = New-Object System.Drawing.Bitmap $r.R, $r.B
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($p.X, $p.Y, 0, 0, $bmp.Size); $g.Dispose()
    $script:frames.Add([pscustomobject]@{ Label = $label; Ms = $clock.ElapsedMilliseconds; Image = $bmp }) | Out-Null
}

New-Item -ItemType Directory -Force $OutDir | Out-Null
$original = $null
$script:game = $null
try {
    if ($Dungeon -ne "") {
        $file = "Assets/MagicDungeon/Dungeons/$Dungeon.dungeon.json"
        if (-not (Test-Path (Join-Path $root "Game\$file"))) { throw "ダンジョンが無い: $file" }
        $original = [IO.File]::ReadAllBytes($list)
        [IO.File]::WriteAllText($list, "{ ""start"": ""$file"" }")
    }
    $script:game = Start-Process -FilePath $exe -ArgumentList ("-app=MagicDungeon $ExtraArgs".Trim()) -WorkingDirectory (Join-Path $root "Game") -PassThru
    for ($i = 0; $i -lt 60 -and (Get-GameWindow) -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 500 }
    Start-Sleep -Milliseconds ([int]($WaitSec * 1000))
    if (-not (Set-GameForeground)) { Write-Warning "ゲームが前面にならない(手前の窓が写っているかもしれない)" }
    Add-Frame "00"

    $n = 1
    foreach ($s in $plan) {
        Send-GameKey $vks[$s.Key] $s.Hold
        for ($i = 0; $i -lt $s.Burst; $i++) { Add-Frame ("{0:00}_b{1:000}" -f $n, $i) }
        Start-Sleep -Milliseconds ([int]($s.Wait * 1000))
        if ($script:game.HasExited) { Write-Warning "ゲームが終了した(手順 $n の後)"; break }
        if ($s.Shot) { Add-Frame ("{0:00}" -f $n) }
        $n++
    }
} finally {
    if ($script:game -and -not $script:game.HasExited) { Stop-Process -Id $script:game.Id }
    if ($null -ne $original) { [IO.File]::WriteAllBytes($list, $original) }
    $csv = @("file,ms")
    foreach ($f in $script:frames) {
        $file = "${Name}_$($f.Label).png"
        $f.Image.Save((Join-Path $OutDir $file)); $f.Image.Dispose()
        $csv += "$file,$($f.Ms)"
    }
    $csv | Out-File (Join-Path $OutDir "${Name}_times.csv") -Encoding utf8
}
"$($script:frames.Count) 枚を保存: $OutDir"
