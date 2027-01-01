"""Import this first: runs the test again on a desktop nobody sees, so that its
windows do not get in the way of whoever is using the computer."""
import ctypes as c
from ctypes import wintypes as w
import os
import subprocess
import sys

class Startup(c.Structure):
    _fields_ = [("cb", w.DWORD), ("r1", w.LPWSTR), ("desktop", w.LPWSTR), ("title", w.LPWSTR),
                ("pos", w.DWORD*7), ("flags", w.DWORD), ("show", w.WORD), ("cb2", w.WORD),
                ("r2", c.c_void_p), ("std", w.HANDLE*3)]

class Process(c.Structure):
    _fields_ = [("process", w.HANDLE), ("thread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]

if os.environ.get("ASMTM_HIDDEN") != "1":
    os.environ["ASMTM_HIDDEN"] = "1"
    u = c.WinDLL("user32", use_last_error=True)
    k = c.WinDLL("kernel32", use_last_error=True)
    u.CreateDesktopW.restype = w.HANDLE
    u.CreateDesktopW.argtypes = [w.LPCWSTR, c.c_void_p, c.c_void_p, w.DWORD, w.DWORD, c.c_void_p]
    k.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
    k.GetExitCodeProcess.argtypes = [w.HANDLE, c.POINTER(w.DWORD)]
    k.GetStdHandle.restype = w.HANDLE
    k.SetHandleInformation.argtypes = [w.HANDLE, w.DWORD, w.DWORD]
    name = "AsmTmTest%u" % os.getpid()
    if not u.CreateDesktopW(name, None, None, 0, 0x10000000, None):
        raise c.WinError(c.get_last_error())
    start = Startup(desktop="WinSta0\\" + name, flags=0x100)
    start.cb = c.sizeof(start)
    for i in range(3):
        start.std[i] = k.GetStdHandle(w.DWORD(0xFFFFFFF6 - i))
        k.SetHandleInformation(start.std[i], 1, 1)
    line = c.create_unicode_buffer(subprocess.list2cmdline([sys.executable, "-u", *sys.argv]))
    info = Process()
    sys.stdout.flush()
    if not k.CreateProcessW(None, line, None, None, True, 0, None, None, c.byref(start), c.byref(info)):
        raise c.WinError(c.get_last_error())
    code = w.DWORD(1)
    k.WaitForSingleObject(info.process, 0xFFFFFFFF)
    k.GetExitCodeProcess(info.process, c.byref(code))
    sys.exit(code.value)
