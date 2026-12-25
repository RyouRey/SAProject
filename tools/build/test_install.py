#!/usr/bin/env python3
"""Uji pemasangan: constructor mod dijalankan apa adanya di atas libGTASA.so 2.10 (Unicorn), berurutan seperti di HP.
pip install unicorn pyelftools; python3 test_install.py libGTASA.so hasil.txt mod1.so [mod2.so ...]
hasil.txt = isi logcat + kode dan GOT game yang berubah. Bandingkan dua susunan dengan diff.
libGTASA hanya dimuat (constructor-nya tidak dijalankan). Libc, log, dan dl tiruan; berkas dan .ini dianggap tidak ada."""
import sys, struct, os
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.arm64_const import *
GTASA, OUT, MODS = sys.argv[1], sys.argv[2], sys.argv[3:]
BASE, NEAR, STUB, STACK, HEAP, END = 0x710000000, 0x712000000, 0x740000000, 0x750000000, 0x760000000, 0x790000000
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
for a, n in ((BASE, 0x2000000), (NEAR, 0x4000000), (STUB, 0x100000), (STACK, 0x800000), (HEAP, 0x20000000), (END, 0x1000)): uc.mem_map(a, n)
uc.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20); uc.reg_write(UC_ARM64_REG_TPIDR_EL0, STACK + 0x700000)
imports, entry = {}, {}
def imp(n): return imports.setdefault(n, STUB + len(imports) * 16)
def load(path, base, game=False):
    e = ELFFile(open(path, 'rb')); d = {}
    for s in e.iter_segments():
        if s['p_type'] != 'PT_LOAD': continue
        b = bytearray(s.data())
        for i in range(0, len(b) - 3, 4) if not game and s['p_flags'] & 1 else ():
            if struct.unpack_from('<I', b, i)[0] & 0xFFFFFFE0 in (0xD50B7B20, 0xD50B7520): struct.pack_into('<I', b, i, 0xD503201F) # bersihkan cache: tidak perlu
        uc.mem_write(base + s['p_vaddr'], bytes(b))
    sec = e.get_section_by_name('.dynsym'); L = list(sec.iter_symbols())
    for i, s in enumerate(L):
        if s['st_shndx'] != 'SHN_UNDEF':
            d[s.name] = base + s['st_value']
            if game: entry[s.name] = base + sec['sh_addr'] + i * 24 + 8 # LimitAdjustment memindahkan simbol di sini
    for n in ('.rela.dyn', '.rela.plt'):
        q = e.get_section_by_name(n)
        for x in q.iter_relocations() if q else ():
            if x['r_info_type'] == 1027: v = base + x['r_addend']
            else: nm = L[x['r_info_sym']].name; v = (d.get(nm) or (gsym.get(nm) if not game else 0) or imp(nm)) + x['r_addend']
            uc.mem_write(base + x['r_offset'], struct.pack('<Q', v & (2**64 - 1)))
    a = e.get_section_by_name('.init_array')
    return d, [] if not a else [struct.unpack('<Q', uc.mem_read(base + a['sh_addr'] + i * 8, 8))[0] for i in range(a['sh_size'] // 8)]
gsym, _ = load(GTASA, BASE, True)
X = lambda i: uc.reg_read(UC_ARM64_REG_X0 + i)
def ret(v): uc.reg_write(UC_ARM64_REG_X0, v & (2**64 - 1))
def rd(a, f): return struct.unpack('<' + f, uc.mem_read(a, struct.calcsize('<' + f)))[0]
def cs(a):
    b = b''
    while a:
        c = bytes(uc.mem_read(a, 1)); a += 1
        if c == b'\0': break
        b += c
    return b.decode('latin1')
import re, math
class Regs: # argumen variadik langsung
    def __init__(s, n): s.g, s.v, s.st = n, 0, uc.reg_read(UC_ARM64_REG_SP)
    def i(s):
        if s.g < 8: s.g += 1; return X(s.g - 1)
        s.st += 8; return rd(s.st - 8, 'Q')
    def f(s):
        if s.v < 8: s.v += 1; return struct.unpack('<d', struct.pack('<Q', uc.reg_read(UC_ARM64_REG_D0 + s.v - 1)))[0]
        s.st += 8; return rd(s.st - 8, 'd')
class Va: # va_list
    def __init__(s, p): s.st, s.gt, s.vt, s.go, s.vo = struct.unpack('<QQQii', uc.mem_read(p, 32))
    def i(s):
        if s.go < 0: s.go += 8; return rd(s.gt + s.go - 8, 'Q')
        s.st += 8; return rd(s.st - 8, 'Q')
    def f(s):
        if s.vo < 0: s.vo += 16; return rd(s.vt + s.vo - 16, 'd')
        s.st += 8; return rd(s.st - 8, 'd')
def fmt(f, a):
    def one(m):
        fl, wd, pr, ln, c = m.groups()
        if c == '%': return '%'
        if wd == '*': wd = str(struct.unpack('<i', struct.pack('<I', a.i() & 0xFFFFFFFF))[0])
        if pr == '.*': pr = '.' + str(a.i() & 0xFFFFFFFF)
        k = '%' + fl + (wd or '') + (pr or '')
        if c == 's': return (k + 's') % cs(a.i())
        if c == 'p': return '<alamat>'
        if c in 'feg': return (k + c) % a.f()
        v = a.i()
        if ln not in ('l', 'll', 'z', 'j'): v &= 0xFFFFFFFF
        if c in 'di': b = 64 if ln in ('l', 'll', 'z', 'j') else 32; v -= (v >> b - 1 & 1) << b
        return chr(v & 255) if c == 'c' else (k + ('d' if c in 'iu' else c)) % v
    return re.sub(r'%([-+ 0#]*)(\*|\d+)?(\.\*|\.\d+)?(hh|h|ll|l|z|j)?([a-zA-Z%])', one, f)
heap, near, log, env, files = [HEAP], [NEAR + 0x2000000], [], {}, {}
def alloc(n): a = heap[0]; heap[0] = a + n + 31 & ~15; return a
def put(p, n, t):
    b = t.encode('latin1'); n and uc.mem_write(p, b[:n - 1] + b'\0'); ret(len(b))
def fopen():
    p = cs(X(0))
    if p != '/proc/self/cmdline': return ret(0)
    h = alloc(16); files[h] = b'com.rockstargames.gtasa\0'; ret(h)
def fread():
    d = files[X(3)][:X(1) * X(2)]; uc.mem_write(X(0), d); ret(len(d) // max(X(1), 1))
def mmap():
    n = X(1) + 4095 & ~4095; a = near[0]; near[0] += n + 0x1000; ret(a) # selalu dalam jangkauan lompatan dari game
def dlsym(): e = entry.get(cs(X(1))); ret(BASE + rd(e, 'Q') if e else imp('_Znwm') if cs(X(1)) == '_Znwm' else 0) # _Znwm milik libc++, ikut ketemu lewat pustaka game
def realloc():
    a = alloc(X(1)); X(0) and uc.mem_write(a, bytes(uc.mem_read(X(0), min(X(1), HEAP + 0x20000000 - X(0))))); ret(a)
def dladdr(): uc.mem_write(X(1), struct.pack('<4Q', 0, BASE, 0, 0)); ret(1)
def cmpn(n, low):
    a, b = cs(X(0))[:n], cs(X(1))[:n]
    if low: a, b = a.lower(), b.lower()
    ret((a > b) - (a < b))
def find(last): s, c = cs(X(0)), chr(X(1) & 255); i = (s.rfind if last else s.find)(c) if c != '\0' else len(s); ret(X(0) + i if i >= 0 else 0)
def fl(f): v = f(struct.unpack('<f', struct.pack('<I', uc.reg_read(UC_ARM64_REG_S0)))[0]); uc.reg_write(UC_ARM64_REG_S0, struct.unpack('<I', struct.pack('<f', v))[0])
def fl2(f):
    a, b = (struct.unpack('<f', struct.pack('<I', uc.reg_read(UC_ARM64_REG_S0 + i)))[0] for i in (0, 1)); uc.reg_write(UC_ARM64_REG_S0, struct.unpack('<I', struct.pack('<f', f(a, b)))[0])
def getenv(): n = cs(X(0)); ret(env[n] if n in env else 0)
def setenv(): env[cs(X(0))] = p = alloc(64); uc.mem_write(p, cs(X(1)).encode() + b'\0'); ret(0)
def pipe(): uc.mem_write(X(0), struct.pack('<ii', 90, 91)); ret(0)
pipebuf = []
def wr(): pipebuf.append(bytes(uc.mem_read(X(1), X(2)))); ret(X(2))
def rdp(): d = pipebuf.pop(0) if pipebuf else b''; uc.mem_write(X(1), d[:X(2)]); d[X(2):] and pipebuf.insert(0, d[X(2):]); ret(len(d[:X(2)]))
zero = lambda: ret(0)
C = dict(_Znwm=lambda: ret(alloc(X(0))), __android_log_print=lambda: log.append(fmt(cs(X(2)), Regs(3))), malloc=lambda: ret(alloc(X(0))), calloc=lambda: ret(alloc(X(0) * X(1))), realloc=realloc, free=zero, mmap=mmap, munmap=zero,
    mprotect=zero, getpagesize=lambda: ret(4096), getuid=lambda: ret(10123), dlopen=lambda: ret(0x1234 if cs(X(0)) == 'libGTASA.so' else 0), dlsym=dlsym, dladdr=dladdr, fopen=fopen, fread=fread, fclose=zero,
    snprintf=lambda: put(X(0), X(1), fmt(cs(X(2)), Regs(3))), sprintf=lambda: put(X(0), 1 << 20, fmt(cs(X(1)), Regs(2))), vsnprintf=lambda: put(X(0), X(1), fmt(cs(X(2)), Va(X(3)))),
    memcpy=lambda: X(2) and uc.mem_write(X(0), bytes(uc.mem_read(X(1), X(2)))), memmove=lambda: X(2) and uc.mem_write(X(0), bytes(uc.mem_read(X(1), X(2)))),
    memset=lambda: X(2) and uc.mem_write(X(0), bytes([X(1) & 255]) * X(2)), strlen=lambda: ret(len(cs(X(0)))), strcmp=lambda: cmpn(None, 0), strncmp=lambda: cmpn(X(2), 0), strcasecmp=lambda: cmpn(None, 1),
    memcmp=lambda: ret(int(bytes(uc.mem_read(X(0), X(2))) != bytes(uc.mem_read(X(1), X(2)))) if X(2) else 0), strncasecmp=lambda: cmpn(X(2), 1), strchr=lambda: find(0), strrchr=lambda: find(1), getenv=getenv, setenv=setenv,
    strcpy=lambda: uc.mem_write(X(0), cs(X(1)).encode('latin1') + b'\0'), strncpy=lambda: uc.mem_write(X(0), cs(X(1)).encode('latin1')[:X(2)].ljust(X(2), b'\0')),
    opendir=lambda: ret(alloc(16)), readdir=zero, closedir=zero, mkdir=zero, pthread_create=zero, pthread_detach=zero, pipe=pipe, write=wr, read=rdp, usleep=zero, rename=zero, remove=zero, __cxa_atexit=zero,
    sigaction=zero, sigaltstack=zero, time=lambda: ret(1700000000), clock_gettime=lambda: (uc.mem_write(X(1), struct.pack('<QQ', 1000, 0)), ret(0)), localtime_r=lambda: ret(X(1)), pthread_key_create=zero, pthread_mutex_init=zero,
    powf=lambda: fl2(math.pow), atan2f=lambda: fl2(math.atan2), fmodf=lambda: fl2(math.fmod), sqrtf=lambda: fl(math.sqrt), sinf=lambda: fl(math.sin), cosf=lambda: fl(math.cos), rand=lambda: ret(4), srand=zero, __system_property_get=zero, getauxval=zero, __register_atfork=zero, pthread_once=zero, stat=lambda: ret(-1), atoi=zero, open=lambda: ret(-1),
    __errno=lambda: ret(HEAP), sysconf=lambda: ret(4096), syscall=zero, access=lambda: ret(-1), fcntl=zero, sem_init=zero, prctl=zero, clock_getres=zero, sched_getcpu=zero, pthread_self=lambda: ret(1), pthread_attr_init=zero, pthread_attr_setdetachstate=zero, pthread_attr_destroy=zero, pthread_cond_init=zero, pthread_atfork=zero, pthread_mutexattr_init=zero, pthread_mutexattr_settype=zero)
def on_stub(u, a, n, d):
    if a % 16: return
    f = names[a]
    if f not in C: raise SystemExit(f'fungsi luar belum ada: {f}')
    k = C[f](); u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
uc.mem_write(STUB, struct.pack('<I', 0xD65F03C0) * 0x40000)
uc.hook_add(UC_HOOK_CODE, on_stub, begin=STUB, end=STUB + 0xFFFFF)
uc.mem_write(HEAP, b'\0' * 64); alloc(64)
SIZE = 0x860000
before = bytes(uc.mem_read(BASE, SIZE)); where = NEAR; mods = []
for m in MODS:
    out, init = load(m, where); mods.append((os.path.basename(m), where)); where += 0x600000
    imp('_Znwm'); names = {v: k for k, v in imports.items()}; log.append('#### ' + os.path.basename(m))
    for f in init:
        if f in (0, 2**64 - 1): continue
        uc.reg_write(UC_ARM64_REG_SP, STACK + 0x600000); uc.reg_write(UC_ARM64_REG_LR, END)
        try: uc.emu_start(f, END)
        except UcError as e:
            pc, lr = uc.reg_read(UC_ARM64_REG_PC), uc.reg_read(UC_ARM64_REG_LR); print('\n'.join(log[-5:]))
            raise SystemExit(f'emulator: {e} {m} pc={pc:x} lr={lr:x} (mod di {mods}, game di {BASE:x})')
after = bytes(uc.mem_read(BASE, SIZE))
def show(v): # tujuan di dalam mod/trampolin berbeda-beda letaknya
    return 'mod' if NEAR <= v < NEAR + 0x4000000 or HEAP <= v < HEAP + 0x20000000 else '%X' % v
with open(OUT, 'w') as f:
    print('\n'.join(log), file=f); print('==== isi game yang berubah', file=f)
    for o in range(0, SIZE, 8):
        if before[o:o + 8] == after[o:o + 8]: continue
        q = struct.unpack_from('<Q', after, o)[0]
        if show(q) == 'mod' or o >= 0x820000: print('%06X %s' % (o, show(q)), file=f); continue
        for k in (0, 4):
            a, b = before[o + k:o + k + 4], after[o + k:o + k + 4]
            if a != b:
                v = struct.unpack('<I', b)[0]
                print('%06X %s' % (o + k, 'lompat ke mod' if v >> 26 in (5, 37) and not 0 <= o + k + ((v & 0x3FFFFFF) - ((v & 0x2000000) << 1)) * 4 < 0x2000000 else 'movz/movk' if v & 0xFF80001F in (0xD2800010, 0xF2800010) else '%08X' % v), file=f)
print('selesai:', OUT, len(log), 'baris log')
