"""Send window messages only to the special build bound to our tagged test session."""
import subprocess as sp
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import time, sys

base=Path(__file__).resolve().parents[1]
dll=next((base/'tests/smtc/bin/Release').glob('*/TestPlayer.dll'))
user=c.WinDLL("user32")
user.FindWindowW.restype=w.HWND
user.SetThreadDpiAwarenessContext(c.c_void_p(-4))
app=None
def read():
    hwnd=w.HWND(user.FindWindowW("MediaPanel.Integration",None))
    pid=w.DWORD()
    user.GetWindowThreadProcessId(hwnd,c.byref(pid))
    if pid.value!=app.pid: return None, []
    title=c.create_unicode_buffer(160)
    user.GetWindowTextW(hwnd,title,160)
    return hwnd, list(map(int,title.value.split()[1:])) if title.value.startswith("test ") else []

def wait(status,at=None,generation=None):
    until=time.monotonic()+1.8
    while time.monotonic()<until:
        h,v=read()
        if v and v[1]==status and (at is None or v[2]==at) and (generation is None or v[0]>generation):
            print("confirmed", v,flush=True)
            return v
        time.sleep(0.04)
    raise RuntimeError(("Unexpected media state",status,at,v))

def press(x,y=92):
    h,v=read()
    assert h and v
    scale=user.GetDpiForWindow(h)/96
    pos=round(x*scale)+65536*round(y*scale)
    for m in (513,514): user.SendMessageW(h,m,0,pos)

player=sp.Popen(['dotnet',str(dll)],stdin=sp.PIPE,stdout=sp.PIPE,text=True)
try:
    assert player.stdout.readline().strip()=="Ready"
    app=sp.Popen([str(base/'.build/integration.exe')])
    v=wait(5,100)
    press(155)
    wait(4)
    press(155)
    v=wait(5)
    assert v[3],"seek unavailable"
    press(155,44)
    v=wait(5,120)
    press(225)
    v=wait(5,generation=v[0])
    press(86)
    wait(5,generation=v[0])
finally:
    if app:
        hwnd,_=read()
        if hwnd: user.PostMessageW(hwnd,275,9,0)
        app.wait(timeout=20)
    lines=player.communicate(input="\n",timeout=8)[0].splitlines()
    print('SMTC events:',lines)
assert lines==['Play','Pause','Seek 120','Next','Previous']
assert app.returncode==0
print("PASS Windows SMTC")
