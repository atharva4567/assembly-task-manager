"""Drive a copy of the app the way a person would: focus, saved settings, refreshing,
the device list and processes that end.  Uses a settings key of its own."""
import hidden  # keeps its windows off the screen
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import winreg

root = Path(__file__).resolve().parents[1]
u = c.WinDLL("user32", use_last_error=True)
k = c.WinDLL("kernel32", use_last_error=True)
u.FindWindowExW.argtypes = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR]
u.FindWindowExW.restype = w.HWND
u.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM, w.UINT, w.UINT, c.POINTER(c.c_size_t)]
u.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u.ShowWindow.argtypes = [w.HWND, c.c_int]
u.SetWindowPos.argtypes = [w.HWND, w.HWND, c.c_int, c.c_int, c.c_int, c.c_int, w.UINT]
u.IsWindowVisible.argtypes = u.IsIconic.argtypes = [w.HWND]
u.GetWindowThreadProcessId.argtypes = [w.HWND, c.c_void_p]
u.SetThreadDpiAwarenessContext.argtypes = [c.c_void_p]
u.SetThreadDpiAwarenessContext(-4)
k.OpenProcess.restype = w.HANDLE
k.ReadProcessMemory.argtypes = k.WriteProcessMemory.argtypes = [w.HANDLE, c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p]
k.K32EnumProcessModules.argtypes = [w.HANDLE, c.c_void_p, w.DWORD, c.POINTER(w.DWORD)]
k.DuplicateHandle.argtypes = [w.HANDLE, w.HANDLE, w.HANDLE, c.c_void_p, w.DWORD, w.BOOL, w.DWORD]
k.SetProcessInformation.argtypes = [w.HANDLE, c.c_int, c.c_void_p, w.DWORD]

class GUI(c.Structure):
    _fields_ = [("size", w.DWORD), ("flags", w.DWORD)] + [(n, w.HWND) for n in "active focus capture menu move caret".split()] + [("rc", w.RECT)]

failed = []
def check(name, ok, info=""):
    print("PASS" if ok else "FAIL", name, info, flush=True)
    if not ok:
        failed.append(name)

def send(handle, msg, wp=0, lp=0):
    result = c.c_size_t()
    if not u.SendMessageTimeoutW(handle, msg, wp, lp, 2, 10000, c.byref(result)):
        raise c.WinError(c.get_last_error())
    return result.value

def until(fn, seconds=6):
    end = time.time()+seconds
    while True:
        value = fn()
        if value or time.time() > end:
            return value
        time.sleep(.05)

def dialog():
    return u.FindWindowExW(None, None, "#32770", None)

with tempfile.TemporaryDirectory(dir=root) as folder:
    tmp = Path(folder)
    shutil.copytree(root/"src", tmp/"src")
    (tmp/"build.bat").write_text((root/"build.bat").read_text().replace("ld -s ", "ld "))  # keep the symbols
    cls, key = "AssemblyWindow"+tmp.name, r"Software\AsmTaskManagerTest"+tmp.name
    for file, old, new in [("window.inc", "AsmTaskManagerWindow", cls), ("details.inc", "AsmTaskManagerDetails", cls+"D"),
                           ("window.inc", "`Software\\\\AsmTaskManager`", "`"+key.replace("\\", "\\\\")+"`"),
                           ("window.inc", "    inv  enable_debug_priv", "    ; no debug privilege")]:
        text = (tmp/"src"/file).read_text(encoding="utf8")
        assert old in text, old
        (tmp/"src"/file).write_text(text.replace(old, new), encoding="utf8")
    subprocess.run(["cmd", "/c", str(tmp/"build.bat")], cwd=tmp, check=True, stdout=subprocess.DEVNULL)
    names = subprocess.run(["nm", tmp/"taskmgr.exe"], check=True, capture_output=True, text=True).stdout
    at = {n: int(v, 16)-0x140000000 for v, _, n in (l.split() for l in names.splitlines() if len(l.split()) == 3)}
    app = helper = None

    def start():
        global app, hwnd, proc, base, edit
        app = subprocess.Popen([tmp/"taskmgr.exe"], cwd=tmp)
        hwnd = until(lambda: u.FindWindowExW(None, None, cls, None))
        proc = k.OpenProcess(0x478, False, app.pid)
        mod, need = c.c_void_p(), w.DWORD()
        assert k.K32EnumProcessModules(proc, c.byref(mod), 8, c.byref(need))
        base = mod.value
        edit = u.FindWindowExW(hwnd, None, "Edit", None)
        time.sleep(1.5)

    def read(name, size, off=0):
        data = c.create_string_buffer(size)
        assert k.ReadProcessMemory(proc, base+at[name]+off, data, size, None)
        return data.raw
    def dword(name, off=0):
        return struct.unpack("<i", read(name, 4, off))[0]
    def write(name, data, off=0):
        assert k.WriteProcessMemory(proc, base+at[name]+off, data, len(data), None)
    def cmd(i):
        send(hwnd, 0x111, i)
    def lists():
        child = None
        while True:
            child = u.FindWindowExW(hwnd, child, "SysListView32", None)
            if not child or u.IsWindowVisible(child):
                return child
    def find(text):
        buf = c.create_unicode_buffer(text)
        send(edit, 12, 0, c.addressof(buf))
    def focus():
        info = GUI(size=c.sizeof(GUI))
        assert u.GetGUIThreadInfo(u.GetWindowThreadProcessId(hwnd, None), c.byref(info))
        return info.focus
    def saved(i):                       # dword i of the saved settings, or None
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as h:
                return struct.unpack_from("<i", winreg.QueryValueEx(h, "Settings")[0], i*4)[0]
        except FileNotFoundError:
            return None
    def leave():
        cmd(101)
        assert app.wait(timeout=10) == 0

    try:
        start()
        # Coming back to the window returns to whatever had the focus.
        cmd(200)
        for name, place in [("filter box", edit), ("list", lists())]:
            cmd(230) if place == edit else cmd(200)
            assert focus() == place
            send(hwnd, 6, 0); send(hwnd, 6, 1)
            check("focus stays in the "+name+" after switching windows", focus() == place)
            u.PostMessageW(hwnd, 0x111, 227, 0)         # About
            box = until(dialog)
            send(box, 0x10)
            until(lambda: not dialog())
            time.sleep(.2)
            check("focus stays in the "+name+" after a message box", focus() == place)
        cmd(230)
        u.ShowWindow(hwnd, 6); time.sleep(.3); u.ShowWindow(hwnd, 9); time.sleep(.3)
        check("focus stays in the filter box after minimizing", focus() == edit)
        cmd(200)

        # Signing out saves, a cancelled sign-out does not.
        cmd(224)
        send(hwnd, 0x16, 0)
        check("nothing is saved when signing out is cancelled", saved(1) is None)
        send(hwnd, 0x16, 1)
        check("settings are saved when signing out", saved(1) == 1, str(saved(1)))

        # Starting it again shows the window that is already there.
        for how, state in [("minimized", 6), ("hidden", 0)]:
            u.ShowWindow(hwnd, state)
            assert subprocess.run([tmp/"taskmgr.exe"], timeout=10).returncode == 0
            check("a second start shows the "+how+" window", until(lambda: u.IsWindowVisible(hwnd) and not u.IsIconic(hwnd)))

        # Efficiency mode can change at any time.
        helper = subprocess.Popen(["ping", "-n", "120", "127.0.0.1"], stdout=subprocess.DEVNULL)
        find("status:efficiency pid:%u" % helper.pid)
        time.sleep(2)
        seen = []
        for on in [1, 0]:
            state = (w.DWORD*3)(1, on, on)
            assert k.SetProcessInformation(int(helper._handle), 4, state, 12)
            seen.append(bool(until(lambda: send(lists(), 0x1004) == on, 4)))
        check("efficiency status follows the process", all(seen), str(seen))
        find("")

        # A menu request without a menu leaves nothing behind.
        find("zzNoSuchProcess")
        send(hwnd, 0x7B, lists(), -1 & 0xFFFFFFFFFFFFFFFF)
        check("menu key on nothing is forgotten", dword("g_menukbd") == 0)
        find("")

        # Refreshing quickly neither measures noise nor uses up the history.
        cmd(214)                                        # paused, so that only F5 samples
        def empty():
            data = read("g_pi", at["g_npi"]-at["g_pi"])
            return sum(x == 0xFFFFFFFF for x in struct.unpack("<%dI" % (len(data)//4), data))
        time.sleep(.4)
        before = empty(); cmd(210); one = before-empty()
        before, begin = empty(), time.time()
        for _ in range(15):
            cmd(210)
        took = time.time()-begin
        check("holding F5 keeps the history", one > 0 and before-empty() <= one*(took/.2+1),
              "%.1f samples in %.2f s" % ((before-empty())/max(one, 1), took))
        write("g_svcfresh", bytes(4))
        check("start types are not read again for other pages", not (cmd(207), cmd(200), dword("g_svcfresh"))[2])
        cmd(205)
        time.sleep(.3)
        check("the services page still lists services", send(lists(), 0x1004) > 50)
        cmd(200)

        # A disk that is pulled out no longer transfers anything.
        size = (at["g_npi"]-at["g_pi"])//14
        disks = [i*size for i in range(dword("g_npi")) if dword("g_pi", i*size) == 2]
        assert disks
        write("g_pi", struct.pack("<I12xQQ", 777, 123456, 654321), disks[0]+24)
        handle = struct.unpack("<Q", read("g_pi", 8, disks[0]+16))[0]
        assert k.DuplicateHandle(proc, handle, None, None, 0, False, 1)     # close it over there
        time.sleep(.3)
        cmd(210)
        left = struct.unpack("<I12xQQ", read("g_pi", 32, disks[0]+24))
        check("a removed disk shows no activity", left == (0, 0, 0), str(left))

        # Arrow keys keep the chosen device in view, and so does resizing.
        cmd(201)
        u.SetWindowPos(hwnd, None, 0, 0, 900, 300, 0x16)
        real = dword("g_npi")
        write("g_npi", struct.pack("<I", 14))
        row = lambda: (66*dword("g_dpi")+48)//96
        view = lambda: dword("g_ch")-dword("g_sth")-dword("g_hdrh")
        ok = True
        for vk in [0x28]*14+[0x26]*14:
            send(hwnd, 0x100, vk)
            top = dword("g_pisel")*row()-dword("g_piscroll")
            ok = ok and -2 <= top and top+row() <= view()+2
        check("arrow keys keep the selected device in view", ok)
        send(hwnd, 0x20A, (-1200 & 0xFFFF) << 16)
        far = dword("g_piscroll")
        u.SetWindowPos(hwnd, None, 0, 0, 900, 14*row()+400, 0x16)
        most = max(0, 14*row()-view())
        check("a taller window takes the scrolling back", far > 0 and dword("g_piscroll") <= most, "%u -> %u, most %u" % (far, dword("g_piscroll"), most))
        write("g_npi", struct.pack("<I", real))
        cmd(200)

        # Details of a process that ended while its menu was open.
        write("g_target", bytes(64))
        write("g_target", struct.pack("<Q", 0xFFFFFFF0), 16)
        write("g_menuact", struct.pack("<I", 1))
        u.PostMessageW(hwnd, 0x111, 184, 0)
        box = until(dialog, 2)
        check("no details for a process that is gone", box and not u.FindWindowExW(None, None, cls+"D", None))
        if box:
            send(box, 0x10)
            until(lambda: not dialog())
        write("g_menuact", struct.pack("<I", 0))

        # A space before the command does no harm.
        mark = tmp/"ran"
        u.PostMessageW(hwnd, 0x111, 100, 0)
        box = until(dialog)
        buf = c.create_unicode_buffer(' "%s" -c "open(\'%s\',\'w\')"' % (Path(sys.executable).with_name("pythonw.exe"), mark.as_posix()))
        field = until(lambda: u.FindWindowExW(box, None, "Edit", None))
        send(field, 12, 0, c.addressof(buf))
        u.PostMessageW(box, 0x111, 1, 0)
        check("Run ignores a leading space", until(mark.exists))

        # Maximized is remembered even when closed from the taskbar.
        u.ShowWindow(hwnd, 3); time.sleep(.2); u.ShowWindow(hwnd, 6); time.sleep(.2)
        leave()
        check("maximized is remembered when closed minimized", saved(10) == 1, str(saved(10)))
        start()
        u.ShowWindow(hwnd, 1); time.sleep(.2); u.ShowWindow(hwnd, 6); time.sleep(.2)
        leave()
        check("and so is not maximized", saved(10) == 0, str(saved(10)))
    finally:
        for x in [app, helper]:
            if x and x.poll() is None:
                x.kill()
                x.wait()
        try:
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, key)
        except FileNotFoundError:
            pass
if failed:
    sys.exit("%u checks failed" % len(failed))
print("Window checks passed")
