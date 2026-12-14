"""Send window messages only to the special build bound to our tagged test session."""
import subprocess as sp
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import time, sys
from measure import Counters, read as counters

base=Path(__file__).resolve().parents[1]
dll=next((base/'tests/smtc/bin/Release').glob('*/TestPlayer.dll'))
user=c.WinDLL("user32")
user.FindWindowW.restype=w.HWND
user.FindWindowExW.restype=w.HWND
user.GetWindow.restype=w.HWND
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

def bounds():
    hwnd,_=read()
    r=w.RECT()
    assert hwnd and user.GetWindowRect(hwnd,c.byref(r))
    return r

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
    r=bounds()
    scale=(r.right-r.left)/338
    offset=r.bottom-r.top-round(142*scale) if y>32 else 0
    pos=round(x*scale)+65536*(round(y*scale)+offset)
    for m in (513,514): user.SendMessageW(h,m,0,pos)

def open_menu():
    press(311,18)
    popup=None
    while True:
        popup=w.HWND(user.FindWindowExW(None,popup,"MediaPanel.Popup","Настройки"))
        assert popup.value, "settings missing"
        pid=w.DWORD()
        user.GetWindowThreadProcessId(popup,c.byref(pid))
        if pid.value==app.pid and user.IsWindowVisible(popup): return popup

def menu_rect(popup):
    r=w.RECT()
    assert user.GetWindowRect(popup,c.byref(r))
    return r

def behind_panel(popup,hwnd):
    above=popup
    while True:
        above=w.HWND(user.GetWindow(above,3))  # GW_HWNDPREV, towards front
        if not above.value: return False
        if above.value==hwnd.value: return True

def profile_menu():
    """Measure window positions, not frames presented by the GPU."""
    from statistics import median
    hwnd,_=read()
    work=w.RECT()
    assert user.SystemParametersInfoW(48,0,c.byref(work),0)
    assert user.SetWindowPos(hwnd,None,work.left+8,work.top+8,0,0,0x15)
    p=bounds()
    assert work.bottom-p.bottom>=round(282*user.GetDpiForWindow(hwnd)/96)
    rows=[[],[]]
    for _ in range(6):
        popup=open_menu()
        for closing in (False,True):
            if closing: user.SendMessageW(popup,256,27,0)
            samples=[]
            start=time.perf_counter()
            while time.perf_counter()-start<.45:
                visible=user.IsWindowVisible(popup)
                edge=menu_rect(popup).bottom if visible else (p.top+p.bottom)//2
                if not samples or samples[-1][1]!=edge:
                    samples.append(((time.perf_counter()-start)*1000,edge))
                if not visible or (not closing and user.GetWindow(popup,4)==hwnd.value): break
                time.sleep(.0008)
            # Hiding precedes cleanup. Don't start another command midway
            # through the previous frame's window and timer cleanup.
            user.SendMessageW(popup,0,0,0)
            assert visible!=closing and user.GetWindow(popup,4)==hwnd.value, (closing,visible,samples)
            if len(samples)<2: raise RuntimeError("Enable animations for motion profiling")
            intervals=[b[0]-a[0] for a,b in zip(samples,samples[1:])]
            steps=[abs(b[1]-a[1]) for a,b in zip(samples,samples[1:])]
            rows[closing].append((len(steps),median(intervals),max(intervals),max(steps)))
    for label,group in zip(('open','close'),rows):
        print(label,'median of six (moves, interval ms, longest ms, largest px):',
              [round(median(v),2) for v in zip(*group)],flush=True)

def verify_menu_placement():
    hwnd,_=read()
    initial=bounds()
    work=w.RECT()
    assert user.SystemParametersInfoW(48,0,c.byref(work),0)
    dpi=user.GetDpiForWindow(hwnd)
    gap=(5*dpi+48)//96
    mw=initial.right-initial.left
    mh=(277*dpi+48)//96
    height=initial.bottom-initial.top
    threshold=work.bottom-height-gap-mh
    cases=[]
    if threshold>=work.top:
        cases.append((work.left,threshold,"below",0))
        cases.append((work.right-mw,work.bottom-height,"above",0))
        if threshold+1-work.top>=mh+gap:
            cases.append((work.left,threshold+1,"above",0))
    # With insufficient vertical clearance only the horizontal choices fit.
    short=max(height,mh)+2*gap
    if work.right-work.left>=2*mw+gap:
        cases.extend([(work.left,work.top+gap,"right",short),
                      (work.right-mw,work.top+gap,"left",short)])
    motion=w.BOOL()
    assert user.SystemParametersInfoW(0x1042,0,c.byref(motion),0)
    for x,y,side,limit in cases:
        user.SendMessageW(hwnd,0x800e,limit,0)
        assert user.SetWindowPos(hwnd,None,x,y,0,0,0x15)
        p=bounds()
        popup=open_menu()
        cx,cy=p.left+mw//2,p.top+height//2
        vertical=side in ("below","above")
        distance={"below":p.bottom-cy+gap+mh,"above":cy-p.top+gap+mh,
                  "right":p.right-cx+gap+mw,"left":cx-p.left+gap+mw}[side]
        def frame():
            r=menu_rect(popup)
            width,visible=r.right-r.left,r.bottom-r.top
            assert work.left<=r.left and r.right<=work.right
            assert work.top<=r.top and r.bottom<=work.bottom
            # The leading edge moves from the midpoint to the old final edge.
            # During the last part of the trip the entire menu is visible.
            travel={"below":r.bottom-cy,"above":cy-r.top,
                    "right":r.right-cx,"left":cx-r.left}[side]
            assert 0<travel<=distance,(side,travel,distance)
            if vertical:
                assert r.left==p.left and width==mw and visible==min(travel,mh)
            else:
                assert r.top==p.top and visible==mh and width==min(travel,mw)
            if travel<distance-gap-2:
                assert behind_panel(popup,hwnd),("menu obscures panel",side,travel)
            return travel
        frames=[]
        until=time.monotonic()+.6
        while time.monotonic()<until:
            frames.append(frame())
            if frames[-1]==distance: break
            time.sleep(.007)
        assert frames[-1]==distance and frames==sorted(frames)
        # The last rectangle is observable before the UI thread finishes
        # restoring ownership in the same frame. Wait for that thread.
        user.SendMessageW(popup,0,0,0)
        assert user.GetWindow(popup,4)==hwnd.value, "menu owner was not restored"
        if motion.value: assert frames[0]<distance//4 and len(set(frames))>1,frames
        else: assert len(frames)==1
        if side in ("above","left"):
            user.SendMessageW(popup,6,0,0)  # WA_INACTIVE
        else:
            user.SendMessageW(popup,256,27,0)
        closing=[]
        until=time.monotonic()+.6
        while user.IsWindowVisible(popup) and time.monotonic()<until:
            closing.append(frame())
            time.sleep(.007)
        assert not user.IsWindowVisible(popup)
        assert closing==sorted(closing,reverse=True),closing
        if motion.value: assert len(set(closing))>1 and closing[-1]<distance//4,closing
        else: assert not closing
        assert (bounds().left,bounds().top)==(p.left,p.top)
        print("PASS menu",side,"height",height,"travel",frames[0],frames[-1],closing[-1:] or "instant",flush=True)
    user.SendMessageW(hwnd,0x800e,0,0)
    assert user.SetWindowPos(hwnd,None,initial.left,initial.top,0,0,0x15)
    popup=open_menu()
    if motion.value:
        # Reverse after a substantial part of the opening. The time available
        # to reopen is proportional to the distance already travelled.
        time.sleep(.105)
        user.SendMessageW(popup,256,27,0)
        time.sleep(.035)
        assert user.IsWindowVisible(popup)
        assert user.GetWindowLongW(popup,-20)&0x20  # clicks pass through during close
        before=menu_rect(popup)
        user.SendMessageW(hwnd,0x21,0,0)  # WM_MOUSEACTIVATE
        assert open_menu().value==popup.value
        after=menu_rect(popup)
        assert not user.GetWindowLongW(popup,-20)&0x20
        assert after.bottom-after.top >= (before.bottom-before.top)*.5
        time.sleep(.21)
        r=menu_rect(popup)
        assert (r.right-r.left,r.bottom-r.top)==(mw,mh)
        user.SendMessageW(popup,256,27,0)
        time.sleep(.2)
        assert not user.IsWindowVisible(popup)
        print("PASS reverse partial open and partial close",flush=True)
        popup=open_menu()
    user.SendMessageW(popup,256,27,0)
    time.sleep(.18)
    assert not user.IsWindowVisible(popup),"Esc during slide"

def zoom(percent):
    popup=open_menu()
    time.sleep(.22)
    scale=user.GetDpiForWindow(popup)/96
    r=menu_rect(popup)
    pad=round(18*scale)
    x=pad+round((r.right-r.left-2*pad)*(percent-75)/75)
    pos=x+65536*round(84*scale)
    for msg in (513,514): user.SendMessageW(popup,msg,0,pos)
    r=menu_rect(popup)
    assert r.right-r.left==bounds().right-bounds().left
    user.SendMessageW(popup,256,27,0)

def art(expected):
    end=time.monotonic()+3
    while time.monotonic()<end:
        hwnd,_=read()
        if not hwnd: raise RuntimeError(("Panel ended",app.poll()))
        height=user.SendMessageW(hwnd,0x800d,0,0)
        if height>=0 and (height>0)==expected:
            time.sleep(.28)
            height=user.SendMessageW(hwnd,0x800d,0,0)
            if height<0 or (height>0)!=expected: continue
            rect=bounds()
            m=Counters()
            m.size=c.sizeof(m)
            if counters(app._handle,c.byref(m),m.size): print("private bytes",m.private)
            print("art",height,"panel",rect.right-rect.left,rect.bottom-rect.top,flush=True)
            return rect.bottom-rect.top
        time.sleep(.03)
    raise RuntimeError(("Unexpected cover",height,expected))

player=sp.Popen(['dotnet',str(dll)],stdin=sp.PIPE,stdout=sp.PIPE,text=True)
try:
    assert player.stdout.readline().strip()=="Ready"
    app=sp.Popen([str(base/'.build/integration.exe')],cwd=base)
    v=wait(5,100)
    compact=art(False)
    assert user.SendMessageW(read()[0],0x800c,0,0)
    (base/'.build/fixture.bgra').replace(base/'.build/system.bgra')
    if '--profile-menu' in sys.argv:
        profile_menu()
        press(27,18)
        art(True)
        profile_menu()
        sys.exit(0)
    verify_menu_placement()
    press(27,18)
    def heights():
        samples=[]
        start=time.monotonic()
        while time.monotonic()-start<.38:
            r=bounds()
            samples.append(r.bottom-r.top)
            time.sleep(.012)
        print("animation",list(dict.fromkeys(samples)),flush=True)
        return samples
    opening=heights()
    expanded=art(True)
    assert expanded>compact
    verify_menu_placement()
    assert user.SendMessageW(read()[0],0x800c,0,0)
    (base/'.build/fixture.bgra').replace(base/'.build/square.bgra')
    press(169)
    wait(4)
    press(169)
    v=wait(5)
    assert v[3],"seek unavailable"
    press(169,44)
    v=wait(5,120)
    press(241)
    v=wait(5,generation=v[0])
    assert compact < art(False) < expanded
    press(241)
    v=wait(5,generation=v[0])
    wide=art(True)
    assert compact < wide < expanded
    zoom(75)
    resizing=heights()
    smaller=art(True)
    assert max(resizing)<=smaller+1, ("image height jumped on resize",resizing,smaller)
    assert user.SendMessageW(read()[0],0x800c,0,0)
    (base/'.build/fixture.bgra').replace(base/'.build/wide.bgra')
    zoom(100)
    assert art(True)==wide
    press(97)
    v=wait(5,generation=v[0])
    assert compact < art(False) < wide
    press(97)
    wait(5,generation=v[0])
    assert art(True)==expanded
    press(27,18)
    closing=heights()
    assert art(False)==compact
    assert opening==sorted(opening) and closing==sorted(closing,reverse=True)

    # Near the lower edge the panel must lift and return to its original anchor.
    work=w.RECT()
    assert user.SystemParametersInfoW(48,0,c.byref(work),0)
    hwnd,_=read()
    assert user.SetWindowPos(hwnd,None,bounds().left,work.bottom-compact-1,0,0,0x15)
    anchor=bounds().top
    user.SendMessageW(hwnd,256,9,0)  # Tab to the disclosure button
    user.SendMessageW(hwnd,256,32,0)
    assert art(True)==expanded and bounds().bottom<=work.bottom
    press(27,18)
    time.sleep(.065)
    press(27,18)
    assert art(True)==expanded
    press(27,18)
    assert art(False)==compact and bounds().top==anchor
    print("PASS keyboard, animation reversal and bottom-edge restoration")
finally:
    if app:
        hwnd,_=read()
        if hwnd: user.PostMessageW(hwnd,275,9,0)
        app.wait(timeout=20)
    lines=player.communicate(input="\n",timeout=8)[0].splitlines()
    print('SMTC events:',lines)
assert lines==['Play','Pause','Seek 120','Next','Next','Previous','Previous']
assert app.returncode==0
print("PASS Windows SMTC")
