import ctypes as c
import os
from pathlib import Path
import statistics
import shutil
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
os.chdir(root)
out = "build/core"
Path("build").mkdir(exist_ok=True)
libs = [arg for line in Path("build.bat").read_text().splitlines()
        for arg in line.split() if arg.startswith("-l")]
subprocess.run(["nasm", "-Werror", "-O2", "-f", "win64", "-I", "src/",
                "-o", out+".obj", "tests/core.asm"], check=True)
mingw = Path(shutil.which("ld")).parent.parent
subprocess.run(["ld", "-L", mingw/"x86_64-w64-mingw32/lib", "-L", mingw/"lib", "--dll", "-e", "0", "--export-all-symbols", "-o",
                out+".dll", out+".obj", *libs], check=True)
dll = c.WinDLL(str(root / (out+".dll")))
u64 = c.c_uint64
_, nrows, pid, members, flags, mem, stride, grp = (u64*8).in_dll(dll, "layout_info")
page = c.addressof(u64.in_dll(dll, "pages"))
rows = (u64*4096).in_dll(dll, "g_procrows")
dll.sort_rows.argtypes = dll.proc_group.argtypes = [c.c_void_p]
dll.group_setopen.argtypes = [u64, c.c_int]
dll.fmt_bits.argtypes = [c.c_wchar_p, u64]
dll.fmt_bytes.argtypes = [c.c_wchar_p, u64, c.c_wchar_p]
count = u64.from_address(page+nrows)

def ids():
    return [u64.from_address(p+pid).value for p in rows[:count.value]]

def bench(fn, loops):
    samples = []
    for _ in range(9):
        start = time.perf_counter_ns()
        for i in range(loops):
            fn()
        samples.append((time.perf_counter_ns()-start)/loops/1000)
    return round(statistics.median(samples), 2)

def snapshot():
    assert dll.check_snapshot() > 0

snapshot()
assert dll.check_identity() == 1
print("Snapshot and all PID lookups, median us", bench(snapshot, 10), flush=True)
for n in [0, 1, 2, 3, 4, 5, 31, 32, 33, 511, 1001, 4096]:
    dll.fixture(n, 0)
    dll.sort_rows(page)
    assert ids() == list(range(1, n+1)), n

def group():
    dll.fixture(4096, 0)
    dll.proc_group(page)

group()
assert ids() == list(range(1, 4097))
print("4096 unique groups including setup and sort, median us", bench(group, 5), flush=True)
dll.fixture(10, 6)
dll.sort_rows(page)
dll.proc_group(page)
assert ids() == [7, 8, 9, 10, 1, 3, 5], ids()
assert u64.from_address(rows[4]+mem).value == 3
dll.group_setopen((1<<63)+1, 1)
dll.fixture(10, 6)
dll.sort_rows(page)
dll.proc_group(page)
assert ids() == [7, 8, 9, 10, 1, 1, 2, 3, 5], ids()

# One expanded pair at capacity adds a header beyond the process limit.
dll.fixture(4096, 2)
dll.proc_group(page)
assert count.value == 4097
# Distinct keys in the same initial slot must stay separate.
dll.fixture(4, 4)
for ptr in rows[:2]:
    u64.from_address(ptr+grp).value = (1<<63)+8193
dll.sort_rows(page)
dll.proc_group(page)
assert ids() == [1, 1, 2, 3]
assert u64.from_address(rows[3]+mem).value == 7
assert dll.service_enabled(161, 4) == 1   # Stop remains available.
assert dll.service_enabled(162, 4) == 0   # Disabled service cannot restart.
assert dll.service_enabled(162, 3) == 1
buf = c.create_unicode_buffer("unchanged", 600)
dll.str_copy(buf, "test", 0)
assert buf.value == "unchanged"
dll.str_copy(buf, "test", 3)
assert buf.value == "te"
dll.command_to_path('"' + 'a'*600 + '"', buf)
assert not buf.value
dll.command_to_path('"C:\\Windows\\explorer.exe" /select', buf)
assert buf.value == r"C:\Windows\explorer.exe", buf.value
# Unquoted, next to a folder named like its first word.
with tempfile.TemporaryDirectory() as folder:
    (Path(folder)/"My").mkdir()
    (Path(folder)/"My App").mkdir()
    exe = Path(folder)/"My App"/"run me.exe"
    exe.touch()
    for tail in ["", " /b", " /a b"]:
        dll.command_to_path(str(exe)+tail, buf)
        assert buf.value == str(exe), buf.value
dll.fmt_count.argtypes = [c.c_wchar_p, u64]
for value in [0, 999, 1000, 999999, 1000000, 999999999, 1000000000, 1234567890, 2**32-1]:
    dll.fmt_count(buf, value)
    assert buf.value == f"{value:,}", buf.value
for value, text in [(0,"0 bps"), (1250000,"1.2 Mbps"), (2**64-1,"18.4 Ebps")]:
    dll.fmt_bits(buf, value)
    assert buf.value == text, buf.value
for value, text in [(0,"0 B"), (1536,"1.5 KB"), (2**64-1,"15.9 EB")]:
    dll.fmt_bytes(buf, value, "")
    assert buf.value == text, buf.value
dll.filter_set.argtypes = [c.c_wchar_p]
dll.amount.argtypes = [c.c_wchar_p, c.c_int]
dll.amount.restype = c.c_int64
for text, kind, value in [("10",1,10), ("2.5",2,25), ("10%",2,100), ("500",3,500<<20), ("500mb",3,500<<20),
                          ("1.5GB",3,3<<29), ("1g",3,1<<30), ("64",4,64<<10), ("2mb/s",4,2<<20), ("100b",3,100),
                          ("",1,-1), ("abc",1,-1), ("5x",3,-1), ("10mbx",3,-1), ("1.",2,10), (".5",2,5), ("1.0001gb",3,1073849198), ("40.9",1,-1), ("40.000",1,40), ("5mb/s",3,-1), ("1.23456789",2,12), ("9"*20,1,-1)]:
    assert dll.amount(text, kind) == value, (text, dll.amount(text, kind))
for text, terms, hit in [("",0,1), ("   ",0,1), ("browser",1,1), ("BROWSER",1,1), ("firefox",1,0), ("!firefox",1,1), ("!browser",1,0),
                         ('"my browser"',1,1), ('"my  browser"',1,0), ("my exe",2,1), ("cpu>10",1,1), ("cpu>12.5",1,0), ("cpu>=12.5",1,1),
                         ("cpu<12.6",1,1), ("cpu=12.5",1,1), ("cpu<=12.4",1,0), ("CPU>10%",1,1), ("mem>500mb",1,1), ("mem>500",1,1),
                         ("mem>1gb",1,0), ("memory<1gb",1,1), ("io>1mb",1,1), ("io>3mb/s",1,0), ("threads>50",1,0), ("threads>39",1,1),
                         ("handles>1000",1,1), ("pid:4321",1,1), ("pid:432",1,0), ("user:system",1,1), ("!user:system",1,0),
                         ("path:windows",1,1), ("status:suspended",1,1), ("status:hung",1,0), ("arch:x86",1,1), ("arch:x64",1,0),
                         ("arch:32-bit",1,1), ("arch:I386",1,1), ("arch:amd64",1,0), ("arch:arm",1,0), ("arch:arm64",1,0), ("arch:invalid",1,0),
                         ("arch:unknown",1,0), ("!arch:arm",1,1), ("threads=40",1,1), ("threads=40.0",1,1), ("threads=40.9",1,0), ("threads>39.5",1,0),
                         ("cpu>=12.59",1,0), ("cpu>12.49",1,1), ("cpu>=12.49",1,1), ("cpu=12.50",1,1), ("cpu=12.51",1,0), ("cpu<12.51",1,1),
                         ("cpu<=12.51",1,1), ("cpu<12.49",1,0), ("cpu>=12.50000001",1,0), ("cpu=12.50000000",1,1), ("cpu<12.50000001",1,1),
                         ("mem>500mb/s",1,0), ("io>1MB/S",1,1), ("mem<600.0000001mb",1,1), ("mem=600mb",1,1),
                         ("cpu>5 mem>500mb",2,1), ("cpu>5 mem>1gb",2,0), ("cpu>",0,1), ("cpu> browser",1,1), ("cpu>abc",1,0),
                         ("!",0,1), ("::",1,0), ("nofield:1",1,0), ("x "*40,40,1)]:
    assert dll.filter_set(text) == terms, (text, dll.filter_set(text))
    assert bool(dll.filter_hit()) == bool(hit), text
dll.filter_set("")
# Family tree: depth first, brothers in sort order, closed branches left out.
dll.proc_ptree.argtypes = [c.c_void_p]
def walk(p, n, closed=()):
    out = [p]
    if p not in closed:
        for child in (2*p, 2*p+1):
            if child <= n:
                out += walk(child, n, closed)
    return out
def tree(n):
    dll.sort_rows(page)
    dll.proc_ptree(page)
for n in [0, 1, 2, 3, 100, 4096]:
    dll.family(n)
    tree(n)
    assert ids() == (walk(1, n) if n else []), n
dll.family(50)
dll.tree_close(3)
tree(50)
assert ids() == walk(1, 50, {3})
dll.family(20)
dll.orphan(5)       # its parent pid was reused by something younger
tree(20)
assert ids() == [p for p in walk(1, 20) if p not in walk(5, 20)] + walk(5, 20), ids()
# Timeline: the ring keeps the newest 2048, services report only final states.
dll.events_fill.argtypes = [c.c_size_t]
dll.events_fill.restype = c.c_size_t
dll.event_at.restype = c.c_uint64
for n in [0, 1, 2047, 2048, 2049, 5000]:
    assert dll.events_fill(n) == min(n, 2048), n
    keys = {dll.event_at(i) & 0xFFFFFFFF for i in range(min(n, 2048))}
    assert keys == set(range(max(1, n-2047), n+1)), n
for before, now, kind in [(1,4,7), (2,4,7), (4,1,8), (3,1,8), (4,4,None), (1,2,None), (4,3,None), (1,1,None)]:
    assert dll.svc_event(before, now) == (kind is not None), (before, now)
    if kind is not None:
        assert dll.event_at(0) >> 32 == kind, (before, now)

# --- Findings of the audit, each with the ordinary case next to it.
OFF = dict(zip("ppid ctime memtick cpu path ncpid ncctime spid screated sthreads sthr thcpu thsize evdetail evsize".split(), (u64*15).in_dll(dll, "offsets")))
def at(name, off=0, kind=u64):
    return kind.from_address(c.addressof(c.c_uint8.in_dll(dll, name))+off)
def proc(i, off, kind=u64):
    return at("g_procs", i*stride+off, kind)
def index(n, p):        # record of pid p in the fixture of n processes
    return n-p

# 1. End process tree: every descendant once, nothing for a stale target.
def collect(root, created):
    at("g_target", pid).value, at("g_target", OFF["ctime"]).value = root, created
    n = dll.tree_collect()
    return [(at("g_tree", i*8).value, at("g_treetime", i*8).value) for i in range(n)]
for n, root in [(1,1), (2,2), (100,1), (100,3), (100,77), (4096,1), (4096,5)]:
    dll.family(n)
    got = collect(root, root)
    assert sorted(got) == sorted((p, p) for p in walk(root, n)), (n, root)
    seen = set()
    for p, _ in got:    # parents come first
        assert p == root or p//2 in seen, (n, root, p)
        seen.add(p)
    assert collect(root, root) == got, "twice in a row"
dll.family(2)           # pid 1 now is another process, and 2 is its child
proc(1, OFF["ctime"]).value, proc(0, OFF["ctime"]).value = 200, 300
assert collect(1, 100) == []
assert collect(1, 200) == [(1, 200), (2, 300)]
assert collect(9, 9) == []
dll.family(20)
dll.orphan(5)           # older than its parent: not a child of it
assert sorted(p for p, _ in collect(1, 1)) == sorted(p for p in walk(1, 20) if p not in walk(5, 20))

# 2. Circles: every row once, and nothing to end.
def circle(n):          # 1 <- 2 <- ... <- n <- 1, all created at the same moment
    dll.family(n)
    for p in range(1, n+1):
        proc(index(n, p), OFF["ppid"]).value = p-1 or n
        proc(index(n, p), OFF["ctime"]).value = 100
for n in [1, 2, 3, 50, 4096]:
    circle(n)
    tree(n)
    assert sorted(ids()) == list(range(1, n+1)), n
    assert collect(1, 100) == ([(1, 100)] if n == 1 else []), n
dll.family(300)         # same age alone is no circle
for i in range(300):
    proc(i, OFF["ctime"]).value = 7
tree(300)
assert ids() == walk(1, 300)
assert len(collect(1, 7)) == 300

# 3. Connections: only those of this very process while it runs.
conn = c.create_string_buffer(512)
def pick(owner, created, gone):
    u64.from_buffer(conn, OFF["ncctime"]).value = created
    c.c_uint32.from_buffer(conn, OFF["ncpid"]).value = owner
    at("g_dgone", 0, c.c_uint32).value = gone
    return dll.dnet_pick(conn)
at("g_dpr", pid).value, at("g_dpr", OFF["ctime"]).value = 55, 1000
assert [pick(55,1000,0), pick(55,1000,1), pick(55,2000,0), pick(55,0,0), pick(56,1000,0)] == [1,0,0,0,0]

# 4. Threads: a reused id starts from nothing.
at("g_dgone", 0, c.c_uint32).value = 0
snap = c.create_string_buffer(1024)
keep = at("g_snap").value
at("g_snap").value = c.addressof(snap)
u64.from_buffer(snap, OFF["spid"]).value, u64.from_buffer(snap, OFF["screated"]).value = 55, 1000
c.c_uint32.from_buffer(snap, OFF["sthreads"]).value = 1
at("g_ncpu").value = 1
at("g_nthread", 0, c.c_uint32).value = 0
at("g_dttick").value = 0
u64.from_buffer(snap, OFF["sthr"]+48).value = 111
for now, created, used, cpu in [(1000,1,100000,0), (2000,1,3100000,300), (3000,2,9100000,0), (4000,2,10100000,100)]:
    at("g_nowtick").value = now
    u64.from_buffer(snap, OFF["sthr"]+16).value, u64.from_buffer(snap, OFF["sthr"]).value = created, used
    dll.dth_refresh()
    assert at("g_threads", OFF["thcpu"], c.c_uint32).value == cpu, (now, at("g_threads", OFF["thcpu"], c.c_uint32).value)
at("g_snap").value = keep

# 5. Timeline: only what was really watched counts.
MB = 1 << 20
dll.look.argtypes = [u64, u64, c.c_int, c.c_int]
def watch(steps):       # (seconds, MB, cpu, disk)  ->  kinds of the events
    dll.family(1)
    for name in ["g_evseq", "g_evlast", "g_disksince"]:
        at(name).value = 0
    at("g_diskhot", 0, c.c_uint32).value = 0
    proc(0, OFF["memtick"]).value = 0        # never seen before
    for t, m, *rest in steps:
        n = dll.look(int(1000000+t*1000), m*MB, *(rest+[0, 0])[:2])
    return [dll.event_at(i) >> 32 for i in range(n)]
CPU, MEM, DISK = 4, 5, 6
level = [(t, 100) for t in range(12)]
assert watch(level) == []
assert watch([(0,100), (11,100), (131,300)]) == []                  # the audit: 120 s apart
assert watch(level+[(132,300), (133,300)]) == []                    # paused, grown meanwhile
assert watch(level+[(132,300), (133,301), (134,500)]) == [MEM]      # and then a real jump
for jump in range(12, 34):                                          # whenever it comes
    assert watch([(t, 100 if t < jump else 300) for t in range(45)]) == [MEM], jump
    assert watch([(t*4+.02*t, 100 if t < jump else 300) for t in range(45)]) == [MEM], jump
assert watch([(t, 100+8*t) for t in range(100)]) == []              # slow growth
assert watch([(t, 100+15*t) for t in range(14)]) == []; assert watch([(t, 100+15*t) for t in range(17)]) == [MEM]
text = c.wstring_at(c.addressof(c.c_uint8.in_dll(dll, "g_events"))+OFF["evdetail"])
watch(level+[(12, 300)])
text = c.wstring_at(c.addressof(c.c_uint8.in_dll(dll, "g_events"))+OFF["evdetail"])
assert text == "Now 300.0 MB, up 200.0 MB within 10 seconds", text
assert watch([(t, 100, 1000) for t in range(5)]) == []
assert watch([(t, 100, 1000) for t in range(60)]) == [CPU]
assert watch([(t*4, 100, 1000) for t in range(3)]) == [CPU]
assert watch([(0,100,1000), (1,100,1000), (121,100,1000), (122,100,1000)]) == []
assert watch([(0,100,1000), (121,100,1000), (122,100,1000), (124,100,1000), (126,100,1000)]) == [CPU]
assert watch([(t, 100, 0, 1000) for t in range(5)]) == []
assert watch([(t, 100, 0, 1000) for t in range(60)]) == [DISK]
assert watch([(0,100,0,1000), (121,100,0,1000), (122,100,0,1000)]) == []
assert watch([(0,100,0,1000), (121,100,0,1000), (124,100,0,1000), (126,100,0,1000)]) == [DISK]

# 6. Search terms are never cut: they may differ in the very last character.
dll.row_matches.argtypes = [c.c_void_p, c.c_void_p]
here = c.addressof(c.c_uint8.in_dll(dll, "g_procs"))
for n in [1, 57, 58, 59, 63, 64, 90]:
    for value, same in [("a"*n+"b", 1), ("a"*n+"c", 0)]:
        for text in ["path:"+"a"*n+"b", 'path:"'+"a"*n+'b"']:
            assert dll.filter_set(text) == 1
            dll.filter_hit()
            data = c.create_unicode_buffer(value)
            c.memmove(here+OFF["path"], data, c.sizeof(data))
            assert dll.row_matches(page, here) == same, (n, text)
# 7. Not known to be either: neither x86 nor x64.
for arch, flag in [("x86", 8), ("x64", 16384), ("unknown", 0)]:
    for bits in [8, 16384, 0]:
        dll.filter_set("arch:"+arch)
        dll.filter_hit()
        proc(0, flags, c.c_uint32).value = bits
        assert dll.row_matches(page, here) == (bits == flag), (arch, bits)
dll.filter_set("")

# 9. A shared name does not make a group when the files are not known.
dll.groupkey.argtypes, dll.groupkey.restype = [u64, u64], u64
nobody = [0xFFFFFFF0, 0xFFFFFFE0]
assert len({dll.groupkey(p, t) for p in nobody for t in (1, 2)}) == 4
assert dll.groupkey(nobody[0], 1) == dll.groupkey(nobody[0], 1)
assert dll.groupkey(os.getpid(), 1) == dll.groupkey(os.getpid(), 2) # same file, one group

# 10. Restart asks Windows whether the service can start again (nothing is changed).
import winreg
a = c.WinDLL("advapi32", use_last_error=True)
a.OpenSCManagerW.restype = a.OpenServiceW.restype = c.c_void_p
a.OpenServiceW.argtypes = [c.c_void_p, c.c_wchar_p, c.c_uint32]
a.CloseServiceHandle.argtypes = dll.startable.argtypes = [c.c_void_p]
scm = a.OpenSCManagerW(None, None, 1)
asked = {True: 0, False: 0}
with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SYSTEM\CurrentControlSet\Services") as top:
    for i in range(winreg.QueryInfoKey(top)[0]):
        name = winreg.EnumKey(top, i)
        handle = a.OpenServiceW(scm, name, 1)       # SERVICE_QUERY_CONFIG only
        if not handle:
            continue
        cfg, need = c.create_string_buffer(8192), c.c_uint32()
        if a.QueryServiceConfigW(c.c_void_p(handle), cfg, 8192, c.byref(need)):
            off = c.c_uint32.from_buffer(cfg, 4).value == 4
            assert dll.startable(handle) == (1058 if off else 0), name
            asked[off] += 1
        a.CloseServiceHandle(handle)
assert min(asked.values()) > 0, asked
handle = a.OpenServiceW(scm, "EventLog", 4)         # without the right to ask: refuse
assert dll.startable(handle) == 5
a.CloseServiceHandle(handle)
a.CloseServiceHandle(scm)

# 11. Each window keeps its own scale and fonts.
D = c.c_uint32
def scale():
    return at("g_dpi", 0, D).value, [at("f_ui", i*8).value for i in range(9)]
for i in range(9):
    at("f_ui", i*8).value, at("g_uifonts", (9+i)*8).value = 100+i, 200+i
at("g_dpi", 0, D).value, at("g_uidpi", 4, D).value = 96, 144
main, other = (96, [100+i for i in range(9)]), (144, [200+i for i in range(9)])
assert scale() == main
assert dll.ui_select(0) == 0 and scale() == main
assert dll.ui_select(1) == 0 and scale() == other
assert dll.ui_select(1) == 1 and scale() == other
assert dll.ui_select(0) == 1 and scale() == main
assert dll.ui_select(1) == 0 and scale() == other
dll.ui_select(0)
print("Audit checks passed, services asked:", asked[False], "startable,", asked[True], "disabled")

# --- Text that was cut says so.
dll.str_fit.argtypes = [c.c_void_p, c.c_wchar_p, c.c_int]
dll.str_fit.restype = u64
def fit(text, room):
    out = c.create_unicode_buffer("~"*40, 41)
    end = dll.str_fit(out, text, room)
    assert out[max(room, 0):] == ("~"*40+"\0")[max(room, 0):], "wrote too far"
    assert room < 1 or end == c.addressof(out)+2*len(out.value.encode("utf-16-le"))//2
    return out.value if room > 0 else None
assert [fit("abcd", n) for n in [6, 5, 4, 3, 2, 1]] == ["abcd", "abcd", "ab\u2026", "a\u2026", "\u2026", ""]
assert [fit("", 5), fit(None, 5), fit("", 1), fit("abc", 0), fit("abc", -1)] == ["", "", "", None, None]
assert [fit("ab\U0001F600cd", n) for n in [7, 6, 5, 4]] == ["ab\U0001F600cd", "ab\U0001F600\u2026", "ab\u2026", "ab\u2026"], "half a character"

# --- Notes about full lists.
pgsize, pgcount, pgleft, maxgroup, maxopen, maxghost, maxev = (u64*7).in_dll(dll, "pg_info")
def pg(i, off):
    return u64.from_address(page+i*pgsize+off)
def dw(name):
    return c.c_uint32.in_dll(dll, name)
def note(i):
    out = c.create_unicode_buffer(200)
    dll.page_note(i, out)
    return out.value
at("g_evseq").value = 0
for i in range(8):
    pg(i, pgcount).value, pg(i, pgleft).value = 4096, 0
assert [note(i) for i in range(8)] == [""]*8
what = {0: "processes", 2: "windows", 3: "startup apps", 4: "users", 5: "services", 6: "connections"}
for i, noun in what.items():
    pg(i, pgleft).value = 1
    assert note(i) == "The list is full: it holds 4,096 of 4,097 "+noun, note(i)
    pg(i, pgleft).value = 0
pg(0, pgleft).value = 1000
assert [note(4), note(2), note(6)] == ["Only 4,096 of 5,096 processes are counted here", "", ""]
pg(0, pgleft).value = 0
for i in range(8):
    pg(i, pgcount).value = 0
for seq, text in [(maxev, ""), (maxev+1, "Only the newest 2,048 of 2,049 events are kept"), (0, "")]:
    at("g_evseq").value = seq
    assert note(7) == text
dw("g_startskip").value = 2
assert note(3) == "Not shown because the name or command is too long: 2"
dw("g_startskip").value = 0
dw("g_npi").value, at("g_ncpu").value, dw("g_ncores").value = 14, 16, 16
for name in ["g_pileft", "g_netleft", "g_gpuleft"]:
    dw(name).value = 2
    assert note(1) == "The list is full: it holds 14 of 16 devices"
    dw(name).value = 0
assert note(1) == ""
at("g_ncpu").value, dw("g_ncores").value = 128, 64
assert note(1) == "The CPU graphs cover 64 of 128 logical processors"
dw("g_ncores").value = 0
assert note(1) == ""
at("g_ncpu").value, dw("g_npi").value = 1, 0

# More groups than there is room for: said, and no process is lost.
def groups(pairs):
    dll.fixture(4096, 2*pairs)
    dll.sort_rows(page)
    dll.proc_group(page)
    return count.value, dw("g_groupleft").value
assert groups(maxgroup) == (4096-maxgroup, 0) and note(0) == ""
assert groups(maxgroup+38) == (4096-maxgroup, 38)
assert note(0) == "Too many groups: 38 more programs are listed process by process"
dw("set_tree").value = 1
assert note(0) == ""
dw("set_tree").value = 0
listed = sum(c.c_uint32.from_address(p+members).value if c.c_uint32.from_address(p+flags).value & 32 else 1 for p in rows[:count.value])
assert listed == 4096
assert groups(3)[1] == 0 and note(0) == ""

# As many open groups as there can be processes, and none is forgotten.
dw("g_nopen").value = 0
dll.group_find.argtypes = [u64]
for i in range(maxopen):
    dll.group_setopen(1000+i, 1)
assert maxopen >= 4096 and all(dll.group_find(1000+i) >= 0 for i in range(0, maxopen, 7))
for i in range(maxopen):
    dll.group_setopen(1000+i, 0)
assert dw("g_nopen").value == 0

# More processes ending at once than stay listed.
dll.family(100)
dll.proc_gone.argtypes = [c.c_void_p]
def gone(n, tick):
    at("g_nowtick").value = tick
    for i in range(n):
        dll.proc_gone(here+i*stride)
    return dw("g_ghostleft").value
dw("g_nghost").value = 0
assert gone(maxghost, 50000) == 0 and note(0) == ""
assert gone(6, 50000) == 6
assert note(0) == "Many processes just ended: 6 more are only in the Timeline"
assert gone(2, 51000) == 2
at("g_nowtick").value = 51000+2500
assert note(0) == ""
dw("g_nghost").value = 0

# --- Graphics: everything opened is given back, whenever it stops.
k = c.WinDLL("kernel32", use_last_error=True)
k.GetProcessHeap.restype = k.GetModuleHandleW.restype = c.c_void_p
k.GetCurrentProcess.restype = c.c_void_p
k.GetProcessHandleCount.argtypes = [c.c_void_p, c.c_void_p]
k.VirtualProtect.argtypes = [c.c_void_p, c.c_size_t, c.c_uint32, c.c_void_p]
close = c.WinDLL("gdi32").D3DKMTCloseAdapter
at("g_heap").value = k.GetProcessHeap()
gasize, gakmt, galuid, maxgpu = (u64*4).in_dll(dll, "gpu_info")
assert not k.GetModuleHandleW("pdh.dll")
def handles():
    n = c.c_uint32()
    k.GetProcessHandleCount(k.GetCurrentProcess(), c.byref(n))
    return n.value
def settle():
    deadline = time.time()+20
    while dw("g_gpustate").value == 1:
        assert time.time() < deadline, "still loading"
        time.sleep(.005)
    return dw("g_gpustate").value
def empty():
    assert [at(n).value for n in ["g_gpuq", "g_gpubuf", "g_pdhlib"]] == [0, 0, 0]
    assert dw("g_nga").value == dw("g_gpuleft").value == 0
    assert not any(c.string_at(c.addressof(c.c_uint8.in_dll(dll, "g_ga")), maxgpu*gasize))
    assert not k.GetModuleHandleW("pdh.dll"), "pdh.dll still loaded"
def stopped():
    dll.gpu_stop()
    assert dw("g_gpustate").value == 0 and at("g_gputhread").value == 0
    empty()
dll.gpu_stop()          # never started
stopped()
dll.gpu_start()
cards = 0
if settle() == 2:
    cards = dw("g_nga").value
    assert cards and dll.gpu_read() > 0 and at("g_gpubuf").value
    kmt = [c.c_uint32(at("g_ga", i*gasize+gakmt, c.c_uint32).value) for i in range(cards)]
    thread = at("g_gputhread").value
    dll.gpu_start()     # a second start does nothing
    assert at("g_gputhread").value == thread and dw("g_gpustate").value == 2
    stopped()
    assert any(h.value for h in kmt) and all(close(c.byref(h)) != 0 for h in kmt if h.value), "adapter left open"
    stopped()           # and a second stop neither
    used = []
    for i in range(14):
        dll.gpu_start()
        assert settle() == 2 and dw("g_nga").value == cards
        dll.gpu_read()
        stopped()
        used.append(handles())
    assert used[-1]-used[4] <= 2, used
    for delay in [0, 0, 0, .001, .003, .01, .02, .04, .08, .15]:    # while it is loading
        dll.gpu_start()
        time.sleep(delay)
        stopped()
    assert handles()-used[-1] <= 2, (used, handles())
else:
    stopped()

# Whatever is missing, the rest is given back and the program goes on without.
def patched(address, data, check):
    old, had = c.c_uint32(), c.string_at(address, len(data))
    assert k.VirtualProtect(address, len(data), 0x40, c.byref(old))
    c.memmove(address, data, len(data))
    try:
        check()
    finally:
        c.memmove(address, had, len(data))
def fails():
    dll.gpu_start()
    assert settle() == 4
    if at("g_gputhread").value:
        k.WaitForSingleObject(c.c_void_p(at("g_gputhread").value), 5000)
    empty()
    stopped()
for name in ["cz_close", "cz_open", "cz_add", "cz_coll", "cz_arr", "cz_fact"]:
    patched(c.addressof(c.c_uint8.in_dll(dll, name)), b"X", fails)
text = "GPU Engine(*)".encode("utf-16-le")
image = Path(out+".dll").read_bytes()
pe = int.from_bytes(image[0x3c:0x40], "little")
start = pe+24+int.from_bytes(image[pe+20:pe+22], "little")
places = []
for i in range(int.from_bytes(image[pe+6:pe+8], "little")):
    va, size, raw = [int.from_bytes(image[start+40*i+j:start+40*i+j+4], "little") for j in (12, 16, 20)]
    hit = image.find(text, raw, raw+size)
    if hit >= 0:
        places.append(dll._handle+va+hit-raw)
assert len(places) == 1
patched(places[0], b"X", fails)         # no such counter
nothread = c.WINFUNCTYPE(c.c_void_p, *[c.c_void_p]*6)(lambda *a: None)
patched(at("imp_thread").value, c.cast(nothread, c.c_void_p).value.to_bytes(8, "little"), fails)
dll.gpu_start()
assert settle() == (2 if cards else 4)  # and nothing is broken for good
stopped()
if cards:               # unloading the library would hide a query left open
    pdh = c.WinDLL("pdh")
    dll.gpu_start()
    assert settle() == 2
    query = c.c_void_p(at("g_gpuq").value)
    assert pdh.PdhCollectQueryData(query) == 0
    dll.gpu_stop()
    assert pdh.PdhCollectQueryData(query) & 0xFFFFFFFF == 0xC0000BBC, "query left open"
print("Notes and graphics checks passed,", cards, "graphics cards")
print("Core checks passed")
