# Composite the actual layered window buffer over solid backgrounds without capturing the desktop.
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class CornerTest {
    [StructLayout(LayoutKind.Sequential)] public struct Rect {public int x,y,right,bottom;}
    [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
    [DllImport("user32")] public static extern IntPtr SendMessageW(IntPtr h,int msg,int wp,int lp);
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr h,int msg,int wp,int lp);
    [DllImport("user32")] public static extern IntPtr GetWindowLongPtrW(IntPtr h,int i);
    [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr dpiContext);
    [DllImport("dwmapi")] public static extern int DwmFlush();
    [DllImport("user32")] public static extern IntPtr WindowFromPoint(long xy);
}
'@
$previousDpi=[CornerTest]::SetThreadDpiAwarenessContext(-4)
$bounds=[Windows.Forms.Screen]::PrimaryScreen.WorkingArea
foreach ($case in @('100:0','75:0','150:0','100:50','100:100','75:75')) {
    $scale,$alpha=$case.Split(':') | ForEach-Object {[int]$_}
    $stream=[IO.File]::Create("$PWD/.build/fixture-settings.bin")
    $writer=[IO.BinaryWriter]::new($stream)
    foreach ($v in @(0x3143504d,($bounds.X+100),($bounds.Y+100),$scale,0,1)) { $writer.Write([int]$v) }
    if ($alpha) {$writer.Write([int]$alpha)}
    $writer.Dispose()
    $app=Start-Process -FilePath "$PWD/.build/fixture.exe" -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 250
    $app.Refresh()
    $wnd=$app.MainWindowHandle
    $r=[CornerTest+Rect]::new()
    if (![CornerTest]::GetWindowRect($wnd,[ref]$r)) {throw 'No test window'}
    $w=$r.right-$r.x
    $h=$r.bottom-$r.y
    $margin=16
    $style=[CornerTest]::GetWindowLongPtrW($wnd,-20).ToInt64()
    Write-Output "Scale $scale size $w x $h style $style"
    [void][CornerTest]::DwmFlush()
    $pt=([int64]($r.y+[int]($h*.68)) -shl 32) -bor ([int64]($r.x+[int]($w*.1)) -band 0xffffffffL)
    if ([CornerTest]::WindowFromPoint($pt) -ne $wnd) {throw "Background does not accept clicks at $alpha%"}
    if (![CornerTest]::SendMessageW($wnd,32780,0,0).ToInt32()) {throw 'No test frame'}
    $frame=[IO.File]::ReadAllBytes("$PWD/.build/fixture.bgra")
    if ($frame.Length -ne 4*$w*$h) {throw 'Unexpected window dimensions'}
    $memory=[Runtime.InteropServices.GCHandle]::Alloc($frame,'Pinned')
    try {
        $layer=[Drawing.Bitmap]::new($w,$h,4*$w,[Drawing.Imaging.PixelFormat]::Format32bppPArgb,$memory.AddrOfPinnedObject())
        foreach ($mode in 'dark','light') {
            $color=if ($mode -eq 'dark') {[Drawing.Color]::FromArgb(26,32,40)} else {[Drawing.Color]::White}
            $bmp=[Drawing.Bitmap]::new(($w+2*$margin),($h+2*$margin))
            $g=[Drawing.Graphics]::FromImage($bmp)
            try {
                $g.Clear($color)
                $g.DrawImageUnscaled($layer,$margin,$margin)
                $name=if ($alpha) {"background-$mode-$scale-$alpha"} else {"corner-$mode-$scale"}
                $bmp.Save((Join-Path $PWD "tests/$name.png"),[Drawing.Imaging.ImageFormat]::Png)
            } finally { $g.Dispose(); $bmp.Dispose() }
        }
    } finally { if ($layer) {$layer.Dispose()}; $memory.Free() }
    [void][CornerTest]::PostMessageW($wnd,275,9,0)
    if (!$app.WaitForExit(3000)) {throw 'Fixture did not exit'}
}
} finally {
    if ($app -and !$app.HasExited) { [void][CornerTest]::PostMessageW($app.MainWindowHandle,275,9,0) }
    if ($previousDpi) {[void][CornerTest]::SetThreadDpiAwarenessContext($previousDpi)}
    Pop-Location
}
