"""Verify the shipped binary without issuing any playback commands or editing preferences."""
import sys, ctypes as c, csv, subprocess, time, statistics
from ctypes import wintypes as w
from measure import root, read, Counters

ui=c.WinDLL("user32")
ui.FindWindowW.restype=w.HWND
ui.FindWindowExW.restype=w.HWND
ui.SendMessageW.restype=c.c_ssize_t
ui.GetWindowLongPtrW.restype=c.c_ssize_t
def owner(h):
    p=w.DWORD()
    ui.GetWindowThreadProcessId(h,c.byref(p))
    return p.value
def require(state, name):
    if not state: raise RuntimeError(name)
    print("PASS",name,flush=True)
def quit_with_menu(panel,pid):
    # Simulate the shell's notification only in our own process.
    ui.PostMessageW(panel,0x8001,1,0x205)
    for _ in range(50):
        h=w.HWND(ui.FindWindowExW(None,None,"#32768",None))
        while h.value:
            if owner(h)==pid and ui.IsWindowVisible(h):
                menu=w.HMENU(ui.SendMessageW(h,0x1e1,0,0))
                buf=c.create_unicode_buffer(64)
                ui.GetMenuStringW(menu,0,buf,64,0x400)
                if buf.value=="Выход" and ui.GetMenuItemCount(menu)==1:
                    for key in [0x28,0x0d]:
                        ui.PostMessageW(h,0x100,key,0)
                        ui.PostMessageW(h,0x101,key,0)
                    return True
            h=w.HWND(ui.FindWindowExW(None,h,"#32768",None))
        time.sleep(0.03)
    return False

if __name__=="__main__":
    exe=root/"output/MediaPanel-2026.4.11.16.exe"
    if ui.FindWindowW("MediaPanel.Native",None): sys.exit('Close your existing panel before this test')
    p=subprocess.Popen([str(exe)])
    before=time.monotonic()
    m=Counters()
    m.size=c.sizeof(m)
    samples=[]
    while time.monotonic()-before<15:
        if not read(p._handle,c.byref(m),m.size): raise c.WinError(c.get_last_error())
        samples.append([round(time.monotonic()-before,3),m.private,m.total,m.peak,m.commit])
        time.sleep(.1)
    h=w.HWND(ui.FindWindowW("MediaPanel.Native",None))
    require(owner(h)==p.pid and ui.IsWindowVisible(h),"visible panel")
    require(ui.GetWindowLongPtrW(h,-20)&128,"tool window")
    require(ui.GetWindowLongPtrW(h,-20)&0x80000,"per-pixel alpha enabled")
    with (root/'tests'/'release.csv').open('w',newline='') as f:
        writer=csv.writer(f)
        writer.writerow(['seconds','private_ws','total_ws','peak_ws','private_commit'])
        writer.writerows(samples)
    for i,name in enumerate(('private_ws','total_ws','peak_ws','private_commit'),1):
        print(name,statistics.median(r[i] for r in samples if r[0]>=2),max(r[i] for r in samples))
    second=subprocess.Popen([str(exe)])
    require(second.wait(timeout=4)==0 and p.poll() is None,"single instance")
    require(quit_with_menu(h,p.pid),"only Exit in tray menu")
    require(p.wait(timeout=6)==0,"normal process exit")
