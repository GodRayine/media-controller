"""External memory sampler. Only starts self-terminating probe builds."""
import sys, time, ctypes as c, csv, subprocess, statistics as stats
from pathlib import Path
from ctypes import wintypes as w

root = Path(__file__).resolve().parents[1]
class Counters(c.Structure):
    _fields_ = [('size', w.DWORD), ('faults', w.DWORD)] + [
        (field,c.c_size_t) for field in
        'peak total peak_paged paged peak_nonpaged nonpaged pagefile peak_pagefile commit private shared'.split()]

read = c.WinDLL("kernel32", use_last_error=True).K32GetProcessMemoryInfo
read.argtypes = [w.HANDLE,c.POINTER(Counters),w.DWORD]
read.restype = w.BOOL
def measure(stage, tag):
    assert stage in ('A','B','C','D')
    app = root/'.build'/f'probe-{stage}.exe'
    t = time.perf_counter()
    p = subprocess.Popen([str(app)],cwd=root/'.build')
    samples = []
    user = c.WinDLL("user32")
    title = c.create_unicode_buffer(160)
    user.FindWindowW.restype = w.HWND
    user.FindWindowExW.restype = w.HWND
    user.SetThreadDpiAwarenessContext(c.c_void_p(-4))
    user.GetGuiResources.argtypes=[w.HANDLE,w.DWORD]
    stress = tag=="interactive" and stage=="D"
    sequence=0
    def point(window,msg,x,y):
        dpi=user.GetDpiForWindow(window)/96
        user.SendMessageW(window,msg,0,round(x*dpi)+65536*round(y*dpi))
    def slider(window,fraction,y):
        rect=w.RECT()
        if not user.GetWindowRect(window,c.byref(rect)): raise c.WinError()
        width=(rect.right-rect.left)*96/user.GetDpiForWindow(window)
        x=18+fraction*(width-36)
        for msg in (513,514): point(window,msg,x,y)
    last = ""
    m = Counters()
    m.size = c.sizeof(m)
    while p.poll() is None:
        if not read(p._handle,c.byref(m),m.size):
            if p.poll() is None: raise c.WinError(c.get_last_error())
            break
        samples.append([round(time.perf_counter()-t,3),m.private,m.total,m.peak,m.commit])
        hwnd = user.FindWindowW("MediaPanel.Probe",None)
        owner = w.DWORD()
        if hwnd:
            user.GetWindowThreadProcessId(w.HWND(hwnd),c.byref(owner))
            if owner.value == p.pid:
                user.GetWindowTextW(w.HWND(hwnd),title,160)
                if title.value.startswith("session=") and last!=title.value:
                    last=title.value
                    print(last,flush=True)
                if stress:
                    elapsed=samples[-1][0]
                    if elapsed>2 and not sequence:
                        for msg in (513,514): point(w.HWND(hwnd),msg,311,15)
                        sequence=1
                    if sequence:
                        menu=None
                        while True:
                            menu=w.HWND(user.FindWindowExW(None,menu,"MediaPanel.Popup","Настройки"))
                            if not menu.value: raise RuntimeError(f"Probe menu not available at {elapsed}s")
                            ident=w.DWORD()
                            user.GetWindowThreadProcessId(menu,c.byref(ident))
                            if ident.value==p.pid and user.IsWindowVisible(menu): break
                        if sequence==1 and elapsed>3:
                            slider(menu,1,82)
                            slider(menu,0.5,156)
                            sequence=2
                        elif 5<elapsed<12:
                            for _ in range(5):
                                for fraction in (0,1):
                                    slider(menu,fraction,82)
                                    sequence+=1
                        samples[-1].extend(user.GetGuiResources(p._handle,i) for i in [0,1])
        time.sleep(0.1)
    if p.wait() or len(samples)<20 or not m.private:
        raise RuntimeError((p.returncode,len(samples),m.private))
    file = root/'tests'/f'{tag}-{stage}.csv'
    with file.open('w',newline='') as f:
        out = csv.writer(f)
        out.writerow(['seconds','private_ws','total_ws','peak_ws','private_commit'] + (['gdi','user'] if stress else []))
        out.writerows(samples)
    if stress:
        print("size changes",sequence-1, "GDI/USER",next(row[5:] for row in samples if row[0]>4),samples[-1][5:])
    print(file.name, 'bytes (median after 2 seconds, max):')
    for i,name in enumerate(('private_ws','total_ws','peak_ws','private_commit'),1):
        print(name, stats.median(row[i] for row in samples if row[0]>=2),max(row[i] for row in samples))
if __name__ == '__main__':
    measure(sys.argv[1],sys.argv[2])
