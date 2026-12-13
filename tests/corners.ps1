# Capture the actual composed window over two solid test surfaces.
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
    [DllImport("user32")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int b,int flags);
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr h,int msg,int wp,int lp);
    [DllImport("user32")] public static extern IntPtr GetWindowLongPtrW(IntPtr h,int i);
    [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr dpiContext);
    [DllImport("dwmapi")] public static extern int DwmFlush();
    [DllImport("user32")] public static extern IntPtr WindowFromPoint(long xy);
}
'@
$previousDpi=[CornerTest]::SetThreadDpiAwarenessContext(-4)
$back=[Windows.Forms.Form]::new()
$back.FormBorderStyle='None'
$back.StartPosition='CenterScreen'
$back.ShowInTaskbar=$false
$back.Size=[Drawing.Size]::new(700,400)
$back.BackColor=[Drawing.Color]::FromArgb(26,32,40)
$back.Show()
$back.Refresh()
$bounds=$back.Bounds
foreach ($case in @('100:0','75:0','150:0','100:50','100:100','75:75')) {
    $scale,$alpha=$case.Split(':') | ForEach-Object {[int]$_}
    $stream=[IO.File]::Create("$PWD/.build/fixture-settings.bin")
    $writer=[IO.BinaryWriter]::new($stream)
    foreach ($v in @(0x3143504d,($bounds.X+35),($bounds.Y+35),$scale,0,1)) { $writer.Write([int]$v) }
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
    $back.Bounds=[Drawing.Rectangle]::new(($r.x-$margin-2),($r.y-$margin-2),($w+2*$margin+4),($h+2*$margin+4))
    $style=[CornerTest]::GetWindowLongPtrW($wnd,-20).ToInt64()
    Write-Output "Scale $scale size $w x $h style $style"
    foreach ($mode in 'dark','light') {
        $back.BackColor=if ($mode -eq 'dark') {[Drawing.Color]::FromArgb(26,32,40)} else {[Drawing.Color]::White}
        $back.Refresh()
        [Windows.Forms.Application]::DoEvents()
        [void][CornerTest]::SetWindowPos($wnd,-1,0,0,0,0,19)
        Start-Sleep -Milliseconds 90
        [void][CornerTest]::DwmFlush()
        $pt=([int64]($r.y+[int]($h*.68)) -shl 32) -bor ([int64]($r.x+[int]($w*.1)) -band 0xffffffffL)
        if ([CornerTest]::WindowFromPoint($pt) -ne $wnd) {throw "Background does not accept clicks at $alpha%"}
        $bmp=[Drawing.Bitmap]::new(($w+2*$margin),($h+2*$margin))
        $g=[Drawing.Graphics]::FromImage($bmp)
        $g.CopyFromScreen(($r.x-$margin),($r.y-$margin),0,0,$bmp.Size)
        $g.Dispose()
        $name=if ($alpha) {"background-$mode-$scale-$alpha"} else {"corner-$mode-$scale"}
        $bmp.Save((Join-Path $PWD "tests/$name.png"),[Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
    }
    [void][CornerTest]::PostMessageW($wnd,275,9,0)
    if (!$app.WaitForExit(3000)) {throw 'Fixture did not exit'}
}
} finally {
    if ($app -and !$app.HasExited) { [void][CornerTest]::PostMessageW($app.MainWindowHandle,275,9,0) }
    if ($back) {$back.Dispose()}
    if ($previousDpi) {[void][CornerTest]::SetThreadDpiAwarenessContext($previousDpi)}
    Pop-Location
}
