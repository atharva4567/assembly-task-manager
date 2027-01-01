"""Smoke-test a separate window class without saving user preferences."""
import hidden  # keeps its windows off the screen
import ctypes as c
from ctypes import wintypes as w
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
u = c.WinDLL("user32", use_last_error=True)
find = u.FindWindowExW
find.argtypes = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR]
find.restype = w.HWND
send = u.SendMessageTimeoutW
send.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM, w.UINT, w.UINT, c.POINTER(c.c_size_t)]
u.IsWindowVisible.argtypes = [w.HWND]

def message(handle, msg, wp=0, lp=0):
    result = c.c_size_t()
    if not send(handle, msg, wp, lp, 2, 10000, c.byref(result)):
        raise c.WinError(c.get_last_error())
    return result.value

def visible_list(hwnd):
    child = None
    while True:
        child = find(hwnd, child, "SysListView32", None)
        if not child or u.IsWindowVisible(child):
            return child

with tempfile.TemporaryDirectory(dir=root) as folder:
    tmp = Path(folder)
    shutil.copytree(root/"src", tmp/"src")
    shutil.copy(root/"build.bat", tmp)
    cls = "AssemblySmoke" + tmp.name
    window = tmp/"src/window.inc"
    source = window.read_text(encoding="utf8").replace("AsmTaskManagerWindow", cls)
    source = source.replace("    inv  settings_save", "    ; no preferences written")
    source = source.replace("    inv  settings_load", "    ; defaults")
    source = source.replace("    inv  enable_debug_priv", "    ; no debug privilege")
    window.write_text(source, encoding="utf8")
    subprocess.run(["cmd", "/c", "build.bat"], cwd=tmp, check=True)
    app = subprocess.Popen([tmp/"taskmgr.exe"], cwd=tmp)
    try:
        for _ in range(200):
            hwnd = find(None, None, cls, None)
            if hwnd or app.poll() is not None:
                break
            time.sleep(.05)
        assert hwnd, app.poll()
        for page in [0, 1, 2, 3, 4, 5, 6, 7, 0]:
            message(hwnd, 0x111, 200+page)
            message(hwnd, 0x111, 210)
            time.sleep(.2)
            child = visible_list(hwnd)
            assert bool(child) == (page != 1), page
            if child:
                n = message(child, 0x1004)
                print("Page", page, "rows", n)
                if page == 0:
                    assert n > 0
        edit = find(hwnd, None, "Edit", None)
        assert edit
        for text in ["zzNoMatchingRow098123zz", ""]:
            buf = c.create_unicode_buffer(text)
            message(edit, 12, 0, c.addressof(buf))
            assert (message(child, 0x1004) == 0) == bool(text)
        for cmd in [172, 172, 171, 171, 214, 212, 225, 224]:
            message(hwnd, 0x111, cmd)
        message(hwnd, 0x111, 101)
        assert app.wait(timeout=10) == 0
        print("Window smoke checks passed")
    finally:
        if app.poll() is None:
            app.kill()
            app.wait()
