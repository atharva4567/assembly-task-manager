"""Run copies built with tiny tables, so that every list on this computer overflows,
and check what they say about it against what Windows counts.  Changes no settings."""
import hidden  # keeps its windows off the screen
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
u = c.WinDLL("user32", use_last_error=True)
k = c.WinDLL("kernel32", use_last_error=True)
a = c.WinDLL("advapi32", use_last_error=True)
ip = c.WinDLL("iphlpapi")
u.FindWindowExW.argtypes = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR]
u.FindWindowExW.restype = w.HWND
u.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM, w.UINT, w.UINT, c.POINTER(c.c_size_t)]
u.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u.RedrawWindow.argtypes = [w.HWND, c.c_void_p, c.c_void_p, w.UINT]
u.GetClientRect.argtypes = u.GetWindowRect.argtypes = [w.HWND, c.POINTER(w.RECT)]
u.GetDpiForWindow.argtypes = u.IsWindowVisible.argtypes = [w.HWND]
u.SetThreadDpiAwarenessContext.argtypes = [c.c_void_p]
u.SetThreadDpiAwarenessContext(-4)       # real pixels, whatever the scale of the screen
k.OpenProcess.restype = k.CreateToolhelp32Snapshot.restype = w.HANDLE
k.ReadProcessMemory.argtypes = [w.HANDLE, c.c_void_p, c.c_void_p, c.c_size_t, c.c_void_p]
k.K32EnumProcessModules.argtypes = [w.HANDLE, c.c_void_p, w.DWORD, c.POINTER(w.DWORD)]
k.CloseHandle.argtypes = [w.HANDLE]
a.OpenSCManagerW.restype = w.HANDLE
a.EnumServicesStatusExW.argtypes = [w.HANDLE, c.c_int, w.DWORD, w.DWORD, c.c_void_p, w.DWORD,
                                    c.c_void_p, c.c_void_p, c.c_void_p, w.LPCWSTR]

def message(handle, msg, wp=0, lp=0):
    result = c.c_size_t()
    if not u.SendMessageTimeoutW(handle, msg, wp, lp, 2, 10000, c.byref(result)):
        raise c.WinError(c.get_last_error())
    return result.value

class App:
    def __init__(self, folder, limits):
        shutil.copytree(root/"src", folder/"src")
        text = (root/"build.bat").read_text()
        assert text.count("ld -s ") == 1
        (folder/"build.bat").write_text(text.replace("ld -s ", "ld "))     # keep the symbols
        self.cls = "AssemblyLimits"+folder.name
        change = [("window.inc", "AsmTaskManagerWindow", self.cls),
                  ("details.inc", "AsmTaskManagerDetails", self.cls+"D"),
                  ("window.inc", "    inv  settings_save", "    ; no preferences written"),
                  ("window.inc", "    inv  settings_load", "    ; defaults"),
                  ("window.inc", "    inv  enable_debug_priv", "    ; no debug privilege")]
        for file, old, new in change+limits:
            path = folder/"src"/file
            source = path.read_text(encoding="utf8")
            source, n = re.subn(old, new, source)
            assert n > 0, (file, old)
            path.write_text(source, encoding="utf8")
        self.build = subprocess.Popen(["cmd", "/c", str(folder/"build.bat")], cwd=folder, stdout=subprocess.DEVNULL)
        self.folder = folder

    def start(self):
        assert self.build.wait() == 0
        names = subprocess.run(["nm", self.folder/"taskmgr.exe"], check=True, capture_output=True, text=True).stdout
        self.at = {n: int(v, 16)-0x140000000 for v, _, n in (l.split() for l in names.splitlines() if len(l.split()) == 3)}
        self.app = subprocess.Popen([self.folder/"taskmgr.exe"], cwd=self.folder)
        self.hwnd = self.window(self.cls)
        self.proc = k.OpenProcess(0x410, False, self.app.pid)
        base, need = c.c_void_p(), w.DWORD()
        assert k.K32EnumProcessModules(self.proc, c.byref(base), 8, c.byref(need))
        self.base = base.value
        time.sleep(1.5)

    def window(self, cls):
        for _ in range(300):
            hwnd = u.FindWindowExW(None, None, cls, None)
            if hwnd:
                return hwnd
            assert self.app.poll() is None, "it ended"
            time.sleep(.02)
        raise AssertionError("no window "+cls)

    def read(self, name, size):
        data = c.create_string_buffer(size)
        assert k.ReadProcessMemory(self.proc, self.base+self.at[name], data, size, None)
        return data.raw

    def note(self, name="g_note"):
        return self.read(name, 400).decode("utf-16-le").split("\0")[0]

    def page(self, i):
        message(self.hwnd, 0x111, 200+i)
        message(self.hwnd, 0x111, 210)
        u.RedrawWindow(self.hwnd, None, None, 0x101)
        return self.note()

    def stop(self):
        if self.app.poll() is None:
            message(self.hwnd, 0x111, 101)
            assert self.app.wait(timeout=10) == 0

def services():
    scm = a.OpenSCManagerW(None, None, 5)
    buf, need, n, resume, total = c.create_string_buffer(0x40000), w.DWORD(), w.DWORD(), w.DWORD(), 0
    while True:
        ok = a.EnumServicesStatusExW(scm, 0, 0x30, 3, buf, len(buf), c.byref(need), c.byref(n), c.byref(resume), None)
        total += n.value
        if ok:
            return total

def connections():
    total = 0
    for call, kind in [(ip.GetExtendedTcpTable, 5), (ip.GetExtendedUdpTable, 1)]:
        for family in [2, 23]:
            buf, size = c.create_string_buffer(1 << 20), w.DWORD(1 << 20)
            assert call(buf, c.byref(size), 0, family, kind, 0) == 0
            total += w.DWORD.from_buffer(buf).value
    return total

def processes():
    ids, need = (w.DWORD*20000)(), w.DWORD()
    assert k.K32EnumProcesses(ids, c.sizeof(ids), c.byref(need))
    return need.value//4-1                                      # without the idle process

def held(text, limit, noun, real, slack):
    match = re.fullmatch(r"The list is full: it holds ([\d,]+) of ([\d,]+) "+noun, text)
    assert match, (noun, text)
    have, total = [int(x.replace(",", "")) for x in match.groups()]
    assert have == limit < total, text
    if real is not None:
        now = real()
        assert abs(total-now) <= slack, (text, now)
    print("  ", text, flush=True)

with tempfile.TemporaryDirectory(dir=root) as folder:
    small = App(Path(folder)/"small", [
        ("process.inc", r"MAXPROC   equ 4096", "MAXPROC   equ 64"),
        ("apps.inc", r"MAXAPPS equ 512", "MAXAPPS equ 1"),
        ("startup.inc", r"MAXSTART equ 128", "MAXSTART equ 2"),
        ("users.inc", r"MAXUSERS equ 64", "MAXUSERS equ 0"),
        ("services.inc", r"MAXSVC equ 2048", "MAXSVC equ 50"),
        ("network.inc", r"MAXCONN   equ 4096", "MAXCONN   equ 20"),
        ("perf.inc", r"MAXPI    equ 14", "MAXPI    equ 2")])
    other = App(Path(folder)/"other", [                         # everything readable, but not listable
        ("process.inc", r"MAXGROUP  equ 512", "MAXGROUP  equ 3"),
        ("timeline.inc", r"MAXEV equ 2048", "MAXEV equ 8"),
        ("services.inc", r"0x40000 ;", "0x4000 ;"),             # the buffer ends before the table does
        ("network.inc", r"MAXCONN   equ 4096", "MAXCONN   equ 20"),
        ("details.inc", r"MAXTHREAD  equ 4096", "MAXTHREAD  equ 2"),
        ("details.inc", r"MAXMODULE  equ 1024", "MAXMODULE  equ 10")])
    normal = App(Path(folder)/"normal", [])
    apps = [small, other, normal]
    for x in apps:
        x.app = None
    try:
        for x in apps:
            x.start()
        held(small.page(0), 64, "processes", processes, 8)
        held(small.page(1), 2, "devices", None, 0)
        held(small.page(2), 1, "windows", None, 0)
        held(small.page(3), 2, "startup apps", None, 0)
        held(small.page(4), 0, "users", None, 0)
        held(small.page(5), 50, "services", services, 0)
        held(small.page(6), 20, "connections", connections, 15)
        # programs that come and go, for the timeline
        for _ in range(3):
            quick = [subprocess.Popen(["ping", "-n", "2", "127.0.0.1"], stdout=subprocess.DEVNULL) for _ in range(12)]
            time.sleep(1.1)
            for q in quick:
                q.kill()
                q.wait()
        text = other.page(0)
        assert re.fullmatch(r"Too many groups: \d+ more programs are listed process by process", text), text
        print("  ", text)
        text = other.page(5)
        have = int(re.search(r"holds (\d+) of", text)[1])
        held(text, have, "services", services, 0)               # counted behind the end of the buffer
        text = other.page(7)
        assert re.fullmatch(r"Only the newest 8 of \d+ events are kept", text), text
        print("  ", text)

        # the details window of the copy itself
        message(other.hwnd, 0x111, 200)
        edit = u.FindWindowExW(other.hwnd, None, "Edit", None)
        text = c.create_unicode_buffer("pid:%u" % other.app.pid)
        assert message(edit, 12, 0, c.addressof(text))
        lists, child = [], None
        while True:
            child = u.FindWindowExW(other.hwnd, child, "SysListView32", None)
            if not child:
                break
            if u.IsWindowVisible(child):
                lists.append(child)
        assert message(lists[0], 0x1004) == 1
        message(lists[0], 0x100, 0x28)                          # arrow down selects it
        u.PostMessageW(other.hwnd, 0x111, 184, 0)
        details = other.window(other.cls+"D")
        time.sleep(.5)
        scale = u.GetDpiForWindow(details)/96
        area = w.RECT()

        def tab(i):
            edges = other.read("g_dtabx", 48)
            x = (int.from_bytes(edges[8*i:8*i+4], "little")+int.from_bytes(edges[8*i+4:8*i+8], "little"))//2
            for msg in [0x201, 0x202]:
                u.PostMessageW(details, msg, 0, int(117*scale) << 16 | x)
            message(details, 0)
            time.sleep(.3)
            u.GetWindowRect(details, c.byref(area))
            bottom, child = area.bottom, None
            while True:
                child = u.FindWindowExW(details, child, "SysListView32", None)
                if not child:
                    return other.note("g_dnote"), None
                if u.IsWindowVisible(child):
                    u.GetWindowRect(child, c.byref(area))
                    return other.note("g_dnote"), bottom-area.bottom

        def threads():
            class ENTRY(c.Structure):
                _fields_ = [(n, w.DWORD) for n in "size use tid pid base delta flags".split()]
            snap, e, n = k.CreateToolhelp32Snapshot(4, 0), ENTRY(28), 0
            ok = k.Thread32First(c.c_void_p(snap), c.byref(e))
            while ok:
                n += e.pid == other.app.pid
                ok = k.Thread32Next(c.c_void_p(snap), c.byref(e))
            k.CloseHandle(snap)
            return n

        def modules():
            found, need = (c.c_void_p*1024)(), w.DWORD()
            assert k.K32EnumProcessModules(other.proc, found, c.sizeof(found), c.byref(need))
            return need.value//8

        assert tab(0) == ("", None)
        text, strip = tab(3)
        held(text, 2, "threads", threads, 2)
        text, room = tab(4)
        assert re.fullmatch(r"Only 20 of all \d+ connections were read, so some may be missing here", text), text
        print("  ", text)
        assert room == strip
        text, room = tab(5)
        held(text, 10, "modules", modules, 0)
        assert room == strip > 20*scale, (room, strip)          # the list makes way for the note
        assert tab(1) == ("", None)

        # the same pages without limits have nothing to say
        assert [normal.page(i) for i in range(8)] == [""]*8
        for x in apps:
            x.stop()
        print("Limit checks passed")
    finally:
        for x in apps:
            if x.app and x.app.poll() is None:
                x.app.kill()
                x.app.wait()
