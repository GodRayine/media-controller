$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName Accessibility
Add-Type -CompilerOptions '/nowarn:1701' -ReferencedAssemblies ([Accessibility.IAccessible].Assembly.Location) -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class UiTest {
    [DllImport("oleacc")] static extern int AccessibleObjectFromWindow(IntPtr hwnd, uint id, ref Guid iid, [MarshalAs(UnmanagedType.Interface)] out Accessibility.IAccessible result);
    public static string Names(IntPtr hwnd) {
        var iid=typeof(Accessibility.IAccessible).GUID;
        Accessibility.IAccessible item;
        int hr=AccessibleObjectFromWindow(hwnd,0xfffffffc,ref iid,out item);
        if(hr!=0) return hr.ToString("X");
        string result="";
        for(int i=1;i<=item.accChildCount;i++) result+=item.get_accName(i)+"|";
        return result;
    }
    [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h, out Rect rect);
    [StructLayout(LayoutKind.Sequential)] public struct Rect {public int x,y,right,bottom;}
    [DllImport("user32")] public static extern IntPtr SendMessageW(IntPtr h, int message, int w, int l);
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr h, int message, int w, int l);
    [DllImport("user32",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowExW(IntPtr parent,IntPtr after,string cls,string title);
    [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32")] public static extern IntPtr GetWindow(IntPtr hwnd,uint cmd);
    public static bool PanelInFront(IntPtr panel,IntPtr popup) {
        while ((popup=GetWindow(popup,3))!=IntPtr.Zero) {
            if (popup==panel) return true;
        }
        return false;
    }
    [DllImport("user32")] public static extern bool IsIconic(IntPtr hwnd);
    [DllImport("user32")] public static extern IntPtr GetWindowLongPtrW(IntPtr hwnd,int idx);
    [DllImport("user32")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
    [DllImport("user32")] public static extern bool SetWindowPos(IntPtr hwnd,IntPtr after,int x,int y,int width,int height,int flags);
    [DllImport("user32")] public static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr dpiContext);
}
'@
$previousDpi=[UiTest]::SetThreadDpiAwarenessContext(-4)
function Get-Box($handle) {
    $rect=[UiTest+Rect]::new()
    if (![UiTest]::GetWindowRect($handle,[ref]$rect)) {throw 'No window'}
    return $rect
}
function Save-View($handle,$file,$bg=255) {
    $rect=Get-Box $handle
    $width=$rect.right-$rect.x
    $height=$rect.bottom-$rect.y
    if (![UiTest]::SendMessageW($handle,32780,0,0).ToInt32()) {throw "Layer capture failed for $file"}
    $frame=[IO.File]::ReadAllBytes("$PWD/.build/fixture.bgra")
    if ($frame.Length -ne 4*$width*$height) {throw "Unexpected surface size for $file"}
    $memory=[Runtime.InteropServices.GCHandle]::Alloc($frame,'Pinned')
    try {
        $bmp=[Drawing.Bitmap]::new($width,$height,4*$width,[Drawing.Imaging.PixelFormat]::Format32bppPArgb,$memory.AddrOfPinnedObject())
        if ($bmp.GetPixel(0,0).A -ne 0 -or $bmp.GetPixel([int]($width/2),[int]($height/2)).A -ne 255) {
            throw "Unexpected alpha at corner or center of $file"
        }
        if ($bg -lt 255) {
            $a=$bmp.GetPixel([int]($width*0.1),[int]($height*0.68)).A
            if ($a -ne $bg) {throw "Background expected $bg got $a"}
            foreach ($pos in @(0.287,0.5,0.713)) {
                if ($bmp.GetPixel([int]($width*$pos),[int]($height*0.67)).A -ne 255) {throw 'Button faded'}
            }
            Write-Host "PASS $file background alpha $a and opaque buttons"
            $bmp.Save((Join-Path $PWD "tests/$file.png"),[Drawing.Imaging.ImageFormat]::Png)
            return
        }
        $partial=0
        for ($y=0;$y -lt [Math]::Min(48,$height/2);$y++) {
            for ($x=0;$x -lt [Math]::Min(48,$width/2);$x++) {
                $a=$bmp.GetPixel($x,$y).A
                if ($a -gt 0 -and $a -lt 255) {$partial++}
                if ($a -ne $bmp.GetPixel(($width-$x-1),$y).A -or
                    $a -ne $bmp.GetPixel($x,($height-$y-1)).A -or
                    $a -ne $bmp.GetPixel(($width-$x-1),($height-$y-1)).A) {throw "Asymmetric corners in $file"}
            }
        }
        if ($partial -lt 3) {throw "Missing anti-aliasing for $file"}
        Write-Host "PASS $file has $partial partially covered pixels per corner"
        $bmp.Save((Join-Path $PWD "tests/$file.png"),[Drawing.Imaging.ImageFormat]::Png)
    } finally {if ($bmp) {$bmp.Dispose()}; $memory.Free()}
}
function Send-Point($msg,$x,$y,$handle=$script:panelWindow,$factor=$script:factor) {
    $pos=([int]($x*$factor))+([int]($y*$factor)*65536)
    [void][UiTest]::SendMessageW($handle,$msg,0,$pos)
}
function Send-Slider($msg,$percent,$y) {
    $rect=Get-Box $m
    $pad=[int][Math]::Floor(18*$dpiScale+.5)
    $fraction=if ($y -eq 156) {$percent/100} else {($percent-75)/75}
    $pixel=$pad+[int](($rect.right-$rect.x-2*$pad)*$fraction)
    Send-Point $msg $pixel ([int]($y*$dpiScale)) $m 1
}
function Press-At($x,$y) {
    Send-Point 513 $x $y
    Send-Point 514 $x $y
}
function Assert-Media($want) {
    for ($i=0;$i -lt 30;$i++) {
        $app.Refresh()
        if ($app.MainWindowTitle -eq $want) {Write-Host "PASS $want";return}
        Start-Sleep -Milliseconds 35
    }
    throw "Expected $want got $($app.MainWindowTitle)"
}
function Assert-True([bool]$ok,$label) {
    if (!$ok) {throw "FAIL $label"}
    Write-Host "PASS $label"
}
function Get-Popup($title) {
    if ($title) {Start-Sleep -Milliseconds 215}
    [uint32]$owner=0
    $popup=[IntPtr]::Zero
    while (($popup=[UiTest]::FindWindowExW(0,$popup,'MediaPanel.Popup',$title)) -ne [IntPtr]::Zero) {
        [void][UiTest]::GetWindowThreadProcessId($popup,[ref]$owner)
        if ($app.Id -eq $owner -and [UiTest]::IsWindowVisible($popup)) {return $popup}
    }
    throw "No visible popup '$title' in fixture process"
}
function Test-Top {return (([UiTest]::GetWindowLongPtrW($h,-20).ToInt64() -band 8) -ne 0)}
function Test-Size($zoom) {
    $pos=Get-Box $h
    Assert-True ([Math]::Abs($pos.right-$pos.x-338*$dpiScale*$zoom/100) -le 0.51) "zoom $zoom"
    Assert-True ([Math]::Abs($pos.bottom-$pos.y-142*$dpiScale*$zoom/100) -le 0.51) "height at $zoom%"
    if ($m -and [UiTest]::IsWindowVisible($m)) {
        $box=Get-Box $m
        Assert-True (($box.right-$box.x) -eq ($pos.right-$pos.x)) "matching menu width at $zoom%"
    }
    $script:factor=($pos.right-$pos.x)/338
}
function Test-Title($zoom,$theme) {
    Test-Size $zoom
    Send-Slider 513 0 156
    Send-Slider 514 0 156
    Save-View $h "title-$theme-$zoom-0"
    $zero=[IO.File]::ReadAllBytes("$PWD/.build/fixture.bgra")
    [void][UiTest]::SendMessageW($m,256,39,0)
    Save-View $h "title-$theme-$zoom-1" 252
    $one=[IO.File]::ReadAllBytes("$PWD/.build/fixture.bgra")
    $box=Get-Box $h
    $width=$box.right-$box.x
    $start=[int](70*$script:factor)
    $left=$width
    $right=-1
    # Compare every subpixel of the title, excluding only the flat panel background.
    for ($y=[int](3*$script:factor); $y -lt [int](32*$script:factor); $y++) {
        $paper=[BitConverter]::ToUInt32($zero,4*($width*$y+$start))
        for ($x=$start; $x -lt $width-$start; $x++) {
            $offset=4*($width*$y+$x)
            $pixel=[BitConverter]::ToUInt32($zero,$offset)
            if ($pixel -eq $paper -and $one[$offset+3] -eq 252) {continue}
            if ($pixel -ne [BitConverter]::ToUInt32($one,$offset)) {throw "Title changed at $x,$y"}
            $left=[Math]::Min($left,$x)
            $right=[Math]::Max($right,$x)
        }
    }
    Assert-True ($right -gt $left -and [Math]::Abs($left+$right+1-$width) -le 3) "centered title, identical at 0% and 1% ($theme, $zoom%)"
}
[IO.File]::WriteAllBytes("$PWD/.build/fixture-settings.bin",[byte[]]@(1,2,3))
$app=Start-Process -FilePath "$PWD/.build/fixture.exe" -WindowStyle Hidden -PassThru
Assert-Media 'test 0 4 100'
$script:panelWindow=$app.MainWindowHandle
$h=$script:panelWindow
$bounds=Get-Box $h
$script:factor=($bounds.right-$bounds.x)/338
Start-Sleep -Milliseconds 120
Save-View $h 'playing'
Press-At 27 18
Start-Sleep -Milliseconds 420
$open=Get-Box $h
Assert-True ($open.bottom-$open.y -gt $bounds.bottom-$bounds.y -and [UiTest]::Names($h) -like '*Скрыть обложку*') 'open without image'
Save-View $h 'missing-cover'
$offset=($open.bottom-$open.y)-($bounds.bottom-$bounds.y)
Send-Point 512 169 (15+$offset/$script:factor)
[void][UiTest]::SendMessageW($h,275,4,0)
$tipBox=Get-Box (Get-Popup '')
Assert-True ($tipBox.bottom -le $open.y+$offset -and $tipBox.bottom -gt $open.y) 'title tooltip above shifted title'
Send-Point 512 169 (44+$offset/$script:factor)
$tipBox=Get-Box (Get-Popup '')
Assert-True ($tipBox.bottom -gt $open.y+$offset -and $tipBox.bottom -lt $open.y+$offset+44*$script:factor) 'time tooltip above shifted seek bar'
[void][UiTest]::SendMessageW($h,675,0,0)
Press-At 27 18
Start-Sleep -Milliseconds 300
$closed=Get-Box $h
Assert-True ($closed.bottom -eq $bounds.bottom -and $closed.y -eq $bounds.y -and [UiTest]::Names($h) -like '*Показать обложку*') 'collapse to original bounds'
Send-Point 512 241 95
Save-View $h 'next-hover'
Send-Point 513 241 95
Save-View $h 'next-pressed'
Send-Point 514 12 95
[void][UiTest]::SendMessageW($h,675,0,0)
Assert-Media 'test 0 4 100'
$names=[UiTest]::Names($h)
Write-Host $names
Assert-True ($names -like "*Закрепить позицию*Настройки*Позиция воспроизведения*Предыдущий трек*Пауза*Следующий трек*") 'MSAA panel'
Press-At 169 92
Assert-Media 'test 0 5 100'
Save-View $h 'paused'
Send-Point 513 90 38
$tipDown=Get-Popup ''
Save-View $tipDown 'seek-down'
Send-Point 512 169 38
Save-View $h 'scrubbing'
Assert-Media 'test 0 5 100'
Send-Point 514 169 38
Assert-Media 'test 0 5 120'
Send-Point 513 223 38
[void][UiTest]::SendMessageW($h,256,27,0)
Send-Point 514 223 38
Assert-Media 'test 0 5 120'
Press-At 321 44
Assert-Media 'test 0 5 240'
Press-At 17 38
Assert-Media 'test 0 5 0'
Press-At 169 92
Assert-Media 'test 0 4 0'
Press-At 241 92
Assert-Media 'test 1 4 0'
Save-View $h 'long-title'
Send-Point 512 169 15
[void][UiTest]::SendMessageW($h,275,4,0)
$tooltip=Get-Popup ''
Save-View $tooltip 'title-tip'
Send-Point 512 169 38
$tooltip=Get-Popup ''
Save-View $tooltip 'time-tip'
[void][UiTest]::SendMessageW($h,675,0,0)
Press-At 97 92
Assert-Media 'test 2 4 0'
[void][UiTest]::SendMessageW($h,16,0,0)
[void][UiTest]::SendMessageW($h,274,0xf020,0)
if (![UiTest]::IsWindowVisible($h)) {throw 'Closed or minimized'}
Assert-True (![UiTest]::IsIconic($h)) 'close and minimize ignored'
$dpiScale=[UiTest]::GetDpiForWindow($h)/96
Test-Size 100
Assert-True ((([UiTest]::GetWindowLongPtrW($h,-20)).ToInt64() -band 128) -eq 128) 'tool window'
Assert-True (!(Test-Top)) 'default z-order'
Press-At 281 15
Assert-True (!(Test-Top)) 'pin independent'
Save-View $h 'pinned'
$targetX=$bounds.x+36
$targetY=$bounds.y+30
[void][UiTest]::SetWindowPos($h,0,$targetX,$targetY,0,0,21)
[void][UiTest]::SendMessageW($h,562,0,0)
Press-At 311 15
$m=Get-Popup 'Настройки'
Save-View $m 'settings'
function Switch-Theme {
    Send-Point 513 35 210 $m $dpiScale
    Send-Point 514 35 210 $m $dpiScale
}
function Test-Theme($mode) {
    $data=[IO.File]::ReadAllBytes("$PWD/.build/fixture-settings.bin")
    Assert-True ([BitConverter]::ToInt32($data,28) -eq $mode) "theme mode $mode"
}
function Set-TestColors($mode,$accent) {
    [void][UiTest]::SendMessageW($h,32783,$mode,$accent)
    Start-Sleep -Milliseconds 160
}
function Read-Pixel($x,$y,$window) {
    if (![UiTest]::SendMessageW($window,32780,0,0).ToInt32()) {throw 'Pixel capture failed'}
    $frame=[IO.File]::ReadAllBytes("$PWD/.build/fixture.bgra")
    $r=Get-Box $window
    $index=[int]($x*$dpiScale)+[int]($y*$dpiScale)*($r.right-$r.x)
    return [BitConverter]::ToUInt32($frame,4*$index) -band 0xffffff
}
Test-Theme 0
Set-TestColors 3 0
Save-View $h 'theme-dark'
Save-View $m 'settings-dark'
Assert-True ((Read-Pixel 169 95 $h) -eq 0xbcc4d0) 'dark system accent shade'
Set-TestColors 1 0x00d7ff
Save-View $h 'system-dark'
Assert-True ((Read-Pixel 169 95 $h) -eq 0xffd700) 'system accent on play button'
Save-View $m 'system-dark-menu'
Assert-True ((Read-Pixel 40 84 $m) -eq 0xffd700) 'system accent on open menu'
Set-TestColors 0 0x990000
Save-View $h 'system-light'
Assert-True ((Read-Pixel 169 95 $h) -eq 0x000099) 'new accent on light theme'
Set-TestColors 2 0
Switch-Theme
Test-Theme 2
Save-View $m 'settings-manual-dark'
Save-View $h 'theme-manual-dark'
Set-TestColors 0 0x00d7ff
Save-View $h 'manual-dark'
Assert-True ((Read-Pixel 169 95 $h) -eq 0xffd700 -and (Read-Pixel 60 65 $h) -lt 0x444444) 'manual dark keeps theme and follows accent'
Set-TestColors 2 0
[void][UiTest]::SendMessageW($m,256,32,0)
Test-Theme 3
[void][UiTest]::SendMessageW($m,256,37,0)
Test-Theme 2
[void][UiTest]::SendMessageW($m,256,39,0)
Test-Theme 3
[void][UiTest]::SendMessageW($m,256,13,0)
Test-Theme 0
[void][UiTest]::SendMessageW($m,256,39,0)
Test-Theme 2
Send-Slider 513 0 156
Send-Slider 514 100 156
Save-View $h 'theme-dark-transparent' 1
[void][UiTest]::SendMessageW($m,256,36,0)
[void][UiTest]::SendMessageW($m,256,9,0)
[void][UiTest]::SendMessageW($m,256,32,0)
Test-Theme 3
[void][UiTest]::SendMessageW($m,256,39,0)
Test-Theme 0
Assert-True ([UiTest]::Names($m) -like "*Поверх всех окон*Масштаб*Прозрачность фона*Тема*Выход*") 'MSAA menu'
Send-Point 513 180 22 $m $dpiScale
Send-Point 514 180 22 $m $dpiScale
Assert-True (Test-Top) 'topmost'
Save-View $m 'settings-enabled'
[void][UiTest]::SendMessageW($m,256,9,0)
Save-View $m 'settings-focus'
[void][UiTest]::SendMessageW($m,256,39,0)
Test-Size 101
[void][UiTest]::SendMessageW($m,256,37,0)
Test-Size 100
[void][UiTest]::SendMessageW($m,256,9,0)
[void][UiTest]::SendMessageW($m,256,35,0)
Save-View $h 'transparent-full' 1
[void][UiTest]::SendMessageW($m,256,36,0)
Save-View $h 'transparent-reset'
Send-Slider 513 0 156
Send-Slider 512 50 156
Save-View $h 'transparent-half' 127
Send-Slider 514 50 156
Save-View $m 'settings-half'
[void][UiTest]::SendMessageW($m,256,39,0)
Save-View $h 'transparency-keyboard' 125
[void][UiTest]::SendMessageW($m,256,37,0)
Save-View $h 'transparency-back' 127
Test-Size 100
[void][UiTest]::SendMessageW($m,256,36,0)
$before=Get-Box $m
Send-Slider 513 150 82
$during=Get-Box $m
Assert-True ($before.x -eq $during.x -and $before.y -eq $during.y -and $before.right -eq $during.right) 'stable while dragging'
Send-Slider 514 150 82
Test-Size 150
Save-View $h 'zoom-150'
Send-Slider 513 75 82
Send-Slider 514 75 82
Test-Size 75
Save-View $h 'zoom-75'
Send-Slider 513 117 82
Send-Slider 514 117 82
Test-Size 117
Save-View $m 'settings-117'
$after=Get-Box $m
Send-Slider 513 50 156
Send-Slider 514 50 156
Switch-Theme
Test-Theme 2
Assert-True ($after.x -eq (Get-Box $h).x) 'menu left alignment'
[void][UiTest]::SendMessageW($m,256,27,0)
if ([UiTest]::IsWindowVisible($m)) {
    Assert-True ((Test-Top) -and [UiTest]::PanelInFront($h,$m)) 'topmost translucent panel above closing menu'
}
$timeout=[Diagnostics.Stopwatch]::StartNew()
while ([UiTest]::IsWindowVisible($m) -and $timeout.ElapsedMilliseconds -lt 600) {Start-Sleep -Milliseconds 10}
Assert-True (![UiTest]::IsWindowVisible($m)) 'menu closes'
Save-View $h 'focus-returned' 127
foreach ($i in 1..3) { [void][UiTest]::SendMessageW($h,256,9,0) }
Save-View $h 'play-focus' 127
Press-At 311 15
if ([UiTest]::GetWindow($m,4) -eq [IntPtr]::Zero) {
    Assert-True ((Test-Top) -and [UiTest]::PanelInFront($h,$m)) 'topmost translucent panel above opening menu'
}
$m=Get-Popup 'Настройки'
Assert-True ([UiTest]::GetWindow($m,4) -eq $h) 'menu owner restored after opening'
Send-Point 513 189 254 $m $dpiScale
Send-Point 514 189 210 $m $dpiScale
Assert-True (!$app.WaitForExit(100) -and [UiTest]::IsWindowVisible($m)) 'release outside Exit cancels'
Test-Theme 2
Send-Point 513 189 254 $m $dpiScale
Send-Point 514 189 254 $m $dpiScale
Assert-True ($app.WaitForExit(3000) -and $app.ExitCode -eq 0) 'exit from settings by mouse'
$app=Start-Process -FilePath "$PWD/.build/fixture.exe" -WindowStyle Hidden -PassThru
Assert-Media 'test 0 4 100'
$script:panelWindow=$app.MainWindowHandle
$h=$script:panelWindow
Test-Size 117

Save-View $h 'transparency-restored' 127
$frame=[IO.File]::ReadAllBytes("$PWD/.build/fixture.bgra")
$box=Get-Box $h
$afterWidth=$box.right-$box.x
Assert-True ($frame[4*(45+10*($afterWidth))+2] -eq 16) 'dark background restored at 50 percent'
Press-At 311 15
$m=Get-Popup 'Настройки'
Send-Slider 513 0 156
Send-Slider 514 0 156
[void][UiTest]::SendMessageW($m,256,27,0)
Save-View $h 'dark-playing'
Assert-True (Test-Top) 'restored z-order'
$after=Get-Box $h
Assert-True ($after.x -eq $targetX -and $after.y -eq $targetY) 'restored coordinates'
[void][UiTest]::SendMessageW($h,513,0,0)
Assert-True ([UiTest]::IsWindowVisible($h)) 'locked background'
Press-At 169 92
Assert-Media 'test 0 5 100'
Press-At 281 15
Assert-True (Test-Top) 'unpin independent'
[void][UiTest]::SendMessageW($h,32778,2,0)
Assert-Media 'test 1 0 0'
Assert-True ([UiTest]::Names($h) -like 'Ничего не играет*') 'empty state'
Save-View $h 'empty'
Press-At 169 92
Press-At 241 92
Press-At 55 38
Start-Sleep -Milliseconds 80
Assert-Media 'test 1 0 0'
[void][UiTest]::SendMessageW($h,32778,3,0)
Assert-Media 'test 2 5 100'
Press-At 97 92
Press-At 15 38
Start-Sleep -Milliseconds 80
Assert-Media 'test 2 5 100'
Press-At 169 92
Assert-Media 'test 2 4 100'
[void][UiTest]::SendMessageW($h,32778,4,0)
Assert-Media 'test 3 4 100'
Send-Point 513 90 38
Send-Point 512 135 38
[void][UiTest]::SendMessageW($h,32778,2,0)
Assert-Media 'test 4 0 0'
Send-Point 514 135 38
Start-Sleep -Milliseconds 80
Assert-Media 'test 4 0 0'
Write-Host 'PASS no-source, partial commands and interrupted seek'

[void][UiTest]::SendMessageW($h,32778,5,0)
Assert-Media 'test 5 4 100'
Assert-True ([UiTest]::Names($h) -like 'Sayonara*') 'short title'
Press-At 311 15
$m=Get-Popup 'Настройки'
foreach ($theme in 'dark','light') {
    if ($theme -eq 'light') {Switch-Theme}
    foreach ($zoom in 75,100,150) {
        Send-Slider 513 $zoom 84
        Send-Slider 514 $zoom 84
        Test-Title $zoom $theme
    }
}
[void][UiTest]::SendMessageW($m,256,27,0)
Press-At 311 15
$m=Get-Popup 'Настройки'
foreach ($i in 1..4) { [void][UiTest]::SendMessageW($m,256,9,0) }
Save-View $m 'exit-focus'
[void][UiTest]::SendMessageW($m,256,13,0)
Assert-True ($app.WaitForExit(3000) -and $app.ExitCode -eq 0) 'exit from settings by keyboard'

} finally {
    if ($previousDpi) {[void][UiTest]::SetThreadDpiAwarenessContext($previousDpi)}
    if ($app -and !$app.HasExited) { [void][UiTest]::PostMessageW($app.MainWindowHandle,275,9,0);$app.WaitForExit(3500) | Out-Null }
    Pop-Location
}
