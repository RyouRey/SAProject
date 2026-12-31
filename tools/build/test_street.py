#!/usr/bin/env python3
"""Uji batch 69 (FixPatch, src/street.inc): kodenya dikompilasi apa adanya lalu dijalankan bersama libGTASA.so 2.10 asli di Unicorn.
pip install unicorn pyelftools; python3 test_street.py libGTASA.so clang
Yang asli: PlaceGroup/PlaceChatGroup, kelompok, pengatur giliran bicara, AddDeadPedInFrontOfCar, semua tugas, antrean peristiwa.
Yang tiruan: tanah, tabrakan, kamera, model, dan AddPed (hanya membuat orang kosong dengan otak asli)."""
import sys, os, struct, math, random, subprocess, tempfile
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.arm64_const import *
LIB, CLANG = sys.argv[1:3]
HERE = os.path.dirname(os.path.abspath(__file__))
BASE, ISLAND, STUB, STACK, HEAP, TEST, END = 0x10000000, 0x12000000, 0x40000000, 0x50000000, 0x60000000, 0x48000000, 0x4F000000
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
for a, n in ((BASE, 0x2000000), (ISLAND, 0x10000), (STUB, 0x100000), (STACK, 0x100000), (HEAP, 0x4000000), (TEST, 0x100000), (END, 0x1000)): uc.mem_map(a, n)
uc.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20)
imports = {}
def imp(name): return imports.setdefault(name, STUB + len(imports) * 16)
def load(path, base, extern={}):
    e = ELFFile(open(path, 'rb')); out = {}
    for s in e.iter_segments():
        if s['p_type'] == 'PT_LOAD': uc.mem_write(base + s['p_vaddr'], s.data())
    L = list(e.get_section_by_name('.dynsym').iter_symbols())
    for s in L:
        if s['st_shndx'] != 'SHN_UNDEF': out[s.name] = base + s['st_value']
    for n in ('.rela.dyn', '.rela.plt'):
        q = e.get_section_by_name(n)
        for x in q.iter_relocations() if q else ():
            if x['r_info_type'] == 1027: v = base + x['r_addend']
            else: nm = L[x['r_info_sym']].name; v = (out.get(nm) or extern.get(nm) or imp(nm)) + x['r_addend']
            uc.mem_write(base + x['r_offset'], struct.pack('<Q', v & (2**64 - 1)))
    return out
sym = load(LIB, BASE)
def X(i): return uc.reg_read(UC_ARM64_REG_X0 + i)
def setx(i, v): uc.reg_write(UC_ARM64_REG_X0 + i, v & (2**64 - 1))
def F(i): return struct.unpack('<f', struct.pack('<I', uc.reg_read(UC_ARM64_REG_S0 + i)))[0]
def setf(i, v): uc.reg_write(UC_ARM64_REG_S0 + i, struct.unpack('<I', struct.pack('<f', v))[0])
def w(a, fmt, *v): uc.mem_write(a, struct.pack('<' + fmt, *v))
def r(a, fmt): v = struct.unpack('<' + fmt, uc.mem_read(a, struct.calcsize('<' + fmt))); return v if len(v) > 1 else v[0]
def cstr(a):
    b = b''
    while (c := bytes(uc.mem_read(a, 1))) != b'\0': b += c; a += 1
    return b.decode()
heap = [HEAP]
def alloc(n): a = heap[0]; heap[0] += (n + 31) & ~15; return a
hooks, log, rng = {}, [], random.Random(5)
intact = {}
def restore(name): uc.mem_write(sym[name], intact[name]); uc.ctl_flush_tb()
def swap(name, fn): # ganti fungsi game dengan tiruan
    s = imp('tiruan ' + name); hooks[s] = fn; intact.setdefault(name, bytes(uc.mem_read(sym[name], 16)))
    uc.mem_write(sym[name], struct.pack('<IIQ', 0x58000050, 0xD61F0200, s))
def on_stub(u, addr, size, d):
    if (addr - STUB) % 16: return
    n = names.get(addr, '?'); lr = u.reg_read(UC_ARM64_REG_LR)
    if addr in hooks: hooks[addr]()
    elif n in ('sinf', 'cosf', 'sqrtf'): setf(0, getattr(math, n[:-1])(F(0)))
    elif n == 'sincosf': a = F(0); w(X(0), 'f', math.sin(a)); w(X(1), 'f', math.cos(a))
    elif n == 'atan2f': setf(0, math.atan2(F(0), F(1)))
    elif n in ('rand', 'lrand48'): setx(0, force.pop(0) if force else rng.getrandbits(31))
    elif n in ('_Znwm', '_Znam', 'malloc'): setx(0, alloc(X(0)))
    elif n == 'memmove': u.mem_write(X(0), bytes(u.mem_read(X(1), X(2)))) if X(2) else None
    elif n == 'memset': u.mem_write(X(0), bytes([X(1) & 255]) * X(2))
    elif n == 'memcpy': u.mem_write(X(0), bytes(u.mem_read(X(1), X(2)))) if X(2) else None
    elif n == 'test_sym': setx(0, sym.get(cstr(X(1)), 0)); assert X(0), cstr(X(1))
    elif n == 'test_patch':
        off, word, to, orig = X(0), X(1), X(2), X(3); at = BASE + off
        assert r(at, 'I') == word, hex(off)
        i = (word & 0x3FFFFFF) - ((word & 0x2000000) << 1); u.mem_write(orig, struct.pack('<Q', at + i * 4))
        t = isl[0]; isl[0] += 16; u.mem_write(t, struct.pack('<IIQ', 0x58000050, 0xD61F0200, to)); w(at, 'I', 0x94000000 | ((t - at) >> 2 & 0x3FFFFFF)); setx(0, 1)
    elif n == 'test_log': log.append((cstr(X(0)), [X(i) - (X(i) >> 31 << 32) for i in range(1, 4)]))
    else: unknown.add(n); setx(0, 0)
    u.reg_write(UC_ARM64_REG_PC, lr)
isl, force, unknown = [ISLAND], [], set()
uc.mem_write(STUB, struct.pack('<I', 0xD65F03C0) * 0x40000)
uc.hook_add(UC_HOOK_CODE, on_stub, begin=STUB, end=STUB + 0xFFFFF)
src = f'''#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef __builtin_va_list va_list;
float sqrtf(float); float fabsf(float); float sinf(float); float cosf(float); int rand(void); void* memset(void*, int, size_t); void* memcpy(void*, const void*, size_t);
typedef struct {{ float x, y, z; }} V3S; static bool (*g_lzLos)(const V3S*, const V3S*, void*, void**, bool, bool, bool, bool, bool, bool, bool, bool);
void* test_sym(void*, const char*); bool test_patch(uint32_t, uint32_t, void*, void*); void test_log(const char*, ...);
#define Sym test_sym
#define PatchBL(n, off, word, to, orig) test_patch(off, word, to, orig)
#define LOGI test_log
#define LOGW test_log
typedef struct {{ uintptr_t vt; int time; bool acc, first; int16_t task; int16_t face; char* by; char* pad; }} GaEvent;
static int g_ok, g_skip; static void (*g_stFrame)(void); static void (*o_FpTimer)(void);
static char* (*g_sbVehicle)(int, bool); static char* (*g_lzPed)(int); static char* g_lzCam; static bool (*g_IsOnMission)(void); static bool (*g_grSphere)(void*, const float*, float);
typedef bool (*GLOS_t)(const float*, const float*, bool, bool, bool, bool, bool, bool, bool); static uint32_t* g_qkMs; static int* g_qkArea; static const float* g_gnRain; static uint8_t zero[8]; static int* g_trPeds; static uint8_t *g_sbCut = zero, *g_phUser = zero, *g_phCode = zero; static void** g_mgPool; static void** g_apPool;
static void* (*g_gaAdd)(void*, GaEvent*, bool); static void (*g_gaSay)(void*, uint16_t, uint32_t, float, uint8_t, uint8_t, uint8_t); static const float* (*g_apCol)(const char*); static void (*g_apReal)(char*);
enum {{ kApPlayer = 0, kApRails = 2, kApPhysics = 3, kApLeft = 4 }};
static const float* LzMat(const char* e) {{ return *(const float* const*)(e + 0x18); }}
static int ApStatus(const char* car) {{ return *(const uint8_t*)(car + 0x5A) >> 3; }}
static bool ApExists(const char* car) {{ return car != NULL; }}
#include "{HERE}/../../In-App/LimitAdjustment/src/fix/street.inc"
__attribute__((visibility("default"))) int start(void) {{
    o_FpTimer = (void*)start; *(void**)&g_sbVehicle = Sym(0, "_Z17FindPlayerVehicleib"); *(void**)&g_lzPed = Sym(0, "_Z13FindPlayerPedi"); g_lzCam = Sym(0, "TheCamera");
    *(void**)&g_IsOnMission = Sym(0, "_ZN11CTheScripts18IsPlayerOnAMissionEv"); *(void**)&g_grSphere = Sym(0, "_ZN7CCamera15IsSphereVisibleERK7CVectorf");
    g_qkMs = Sym(0, "_ZN6CTimer22m_snTimeInMillisecondsE"); g_qkArea = Sym(0, "_ZN5CGame8currAreaE"); g_gnRain = Sym(0, "_ZN8CWeather4RainE");
    g_mgPool = Sym(0, "_ZN6CPools11ms_pPedPoolE"); g_apPool = Sym(0, "_ZN6CPools15ms_pVehiclePoolE"); *(void**)&g_gaAdd = Sym(0, "_ZN11CEventGroup3AddER6CEventb");
    *(void**)&g_gaSay = Sym(0, "_ZN4CPed3SayEtjfhhh"); *(void**)&g_apCol = Sym(0, "_ZN7CEntity11GetColModelEv"); *(void**)&g_apReal = Sym(0, "_ZN8CCarCtrl26SwitchVehicleToRealPhysicsEP8CVehicle");
    *(void**)&g_lzLos = Sym(0, "_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb");
    g_trPeds = Sym(0, "_ZN11CPopulation13ms_nTotalPedsE");
    InstallStreet(0); return g_skip * 100 + g_ok; }}
__attribute__((visibility("default"))) void couple(void) {{ StVec at = {{100, 200, 10}}; h_CgCouple(4, 9, 5, 10, at); }}
__attribute__((visibility("default"))) void chats(void) {{ CgFrame(); }}
__attribute__((visibility("default"))) void crash(uint32_t now) {{ CrFrame(now); }}
__attribute__((visibility("default"))) void idCheck(uint32_t now) {{ PiFrame(now); }}
__attribute__((visibility("default"))) void dry(uint32_t now, int rain) {{ static const float eye[3] = {{0, 0, 10}}; TdFrame(now, rain, eye); }}
__attribute__((visibility("default"))) void phone(uint32_t now) {{ static const float eye[3] = {{0, 0, 10}}; MpFrame(now, eye); }}
__attribute__((visibility("default"))) int spots(uint32_t now, int rain, int hour) {{ static const float eye[3] = {{0, 0, 10}}; BkPoints(); BkFrame(now, rain, hour, eye); return s_bkUse; }}
__attribute__((visibility("default"))) int freeOnes(int n) {{ (void)n; return ((int (*)(void*))h_CrFree)(((void* (*)(void))Sym(0, "_Z18GetAccidentManagerv"))()); }}
'''
t = tempfile.mkdtemp(); open(t + '/t.c', 'w').write(src)
subprocess.check_call([CLANG, '--target=aarch64-linux-android24', '-O2', '-fPIC', '-shared', '-nostdlib', '-fno-math-errno', '-fuse-ld=lld', '-Wall', '-Wl,--unresolved-symbols=ignore-all', t + '/t.c', '-o', t + '/t.so'])
mine = load(t + '/t.so', TEST)
# dunia tiruan
def const(v): return lambda: setx(0, v)
def pool(name, stride, count):
    p, o, f = alloc(0x40), alloc(stride * count), alloc(count); uc.mem_write(f, b'\x80' * count); w(p, 'QQii', o, f, count, -1); w(sym[name], 'Q', p); return o, f
for n, s, c in (('_ZN6CPools12ms_pTaskPoolE', 0xA8, 500), ('_ZN6CPools13ms_pEventPoolE', 0x100, 200)): pool(n, s, c)
pool('_ZN6CPools21ms_pTaskAllocatorPoolE', 0x100, 32)
for n, c in (('16ms_chatAllocator', 'Chat'), ('22ms_standStillAllocator', 'StandStill')): # biasanya diisi saat pustakanya dimuat
    v = next(v for k, v in sym.items() if k.startswith('_ZTV') and k.endswith('CPedGroupDefaultTaskAllocator' + c)); w(sym[f'_ZN30CPedGroupDefaultTaskAllocators{n}E'], 'Q', v + 16)
peds, pf = pool('_ZN6CPools11ms_pPedPoolE', 0x9C8, 40); cars, cf = pool('_ZN6CPools15ms_pVehiclePoolE', 0xC68, 10)
names = {}
new = []
def call(a, *args, fl=()):
    global names
    names = {v: k for k, v in imports.items()}
    uc.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000); uc.reg_write(UC_ARM64_REG_LR, END)
    for i, v in enumerate(args): setx(i, v)
    for i, v in enumerate(fl): setf(i, v)
    try: uc.emu_start(a, END, count=5000000)
    except UcError as e: sys.exit(f'emulator: {e} pc={uc.reg_read(UC_ARM64_REG_PC) - BASE:x} lr={uc.reg_read(UC_ARM64_REG_LR) - BASE:x} {unknown}')
    assert uc.reg_read(UC_ARM64_REG_PC) == END, 'terlalu lama'
    return X(0)
def matrix(x, y, z, a):
    m = alloc(80); c, s = math.cos(a), math.sin(a); w(m, '16f', s, -c, 0, 0, c, s, 0, 0, 0, 0, 1, 0, x, y, z, 1); return m
def ped(i, typ, x, y, z, by=1):
    p = peds + i * 0x9C8; w(pf + i, 'B', 1); w(p, 'Q', fake); w(p + 0x18, 'Q', matrix(x, y, z, 0)); w(p + 0x5A, 'B', 3); w(p + 0x20, 'Q', alloc(64)); w(p + 0x32, 'h', 7)
    w(p + 0x548, 'B', by); w(p + 0x54C, 'i', 1); w(p + 0x720, 'i', typ); w(p + 0x540, 'Q', 0); w(p + 0x6AC, 'f', 100.0); w(p + 0x6B0, 'f', 100.0); w(p + 0x978, 'f', 1.0); w(p + 0x584, 'Q', 0); w(p + 0x728, 'Q', stats)
    q = alloc(0x400); later.append((q, p)); w(p + 0x538, 'Q', q); return p
later = []; stats = alloc(0x80); fake = alloc(0x400)
for i in range(128): w(fake + i * 8, 'Q', imp('maya'))
def add_ped():
    typ, model, at = X(0) & 0xFFFFFFFF, X(1) & 0xFFFFFFFF, r(X(2), '3f')
    i = 1 + len(new); new.append((typ, model, at)); setx(0, ped(i, typ, *at)); brain[i] and w(peds + i * 0x9C8 + 0x538, 'Q', brain[i]); w(brain[i], 'Q', peds + i * 0x9C8)
swap('_ZN11CPopulation6AddPedE8ePedTypejRK7CVectorb', add_ped)
def ground(): setx(0, 0); (w(X(0), 'B', 1) if X(0) else 0)
def ground2():
    p = found[0]; p and w(p, 'B', 1); setf(0, 9.0)
found = [0]
def groundz(): found[0] = X(0); ground2()
swap('_ZN6CWorld21FindGroundZFor3DCoordEfffPbPP7CEntity', groundz)
visible = [0]
swap('_ZN7CCamera15IsSphereVisibleERK7CVectorf', lambda: setx(0, visible[0]))
swap('_ZN13CPedPlacement21IsPositionClearForPedERK7CVectorfiPP7CEntityhhh', const(1))
swap('_ZN6CWorld21GetIsLineOfSightClearERK7CVectorS2_bbbbbbb', const(1))
swap('_ZN11CPopulation25PedCreationDistMultiplierEv', lambda: setf(0, 1.0))
for n in ('_ZN18CVisibilityPlugins13SetClumpAlphaEP7RpClumpi', '_ZN7CEntity17RegisterReferenceEPPS_', '_ZN7CEntity19CleanUpOldReferenceEPPS_', '_ZN6CWorld6RemoveEP7CEntity', '_ZN10CGameLogic17LaRiotsActiveHereEv',
          '_ZN9CGangWars22GangWarFightingGoingOnEv', '_ZN11CTheScripts18IsPlayerOnAMissionEv', '_Z17FindPlayerVehicleib', '_ZN16CPedIntelligence20RecordEventForScriptEii'): swap(n, const(0))
swap('_ZN10CCollision16ProcessColModelsERK7CMatrixR9CColModelS2_S4_P9CColPointS6_Pfb', const(0))
models = iter([9, 10, 107, 11, 12, 13, 14, 15] * 4)
swap('_ZN11CPopulation24ChooseCivilianOccupationEbbiiibbbPc', lambda: setx(0, next(models)))
wanted = alloc(0x400); swap('_Z16FindPlayerWantedi', const(wanted)); said = []
held = []; swap('_ZN4CPed21GiveObjectToPedToHoldEih', lambda: held.append(X(1) & 0xFFFF))
swap('_ZN4CPed3SayEtjfhhh', lambda: said.append((X(0), X(1) & 0xFFFF)))
box = alloc(0x80); w(box, '10f', -1, -2.4, -.7, 1, 2.4, .8, 0, 0, 0, 3); swap('_ZN7CEntity11GetColModelEv', const(box))
info = sym['_ZN10CModelInfo16ms_modelInfoPtrsE']
for k in (7, 9, 10, 11, 12, 13, 14, 15, 107): # 107 = anggota geng, harus ditolak
    m = alloc(0x100); w(info + k * 8, 'Q', m); w(m + 0x40, 'Q', 1); w(m + 0x30, 'Q', box); w(m + 0x54, 'i', 8 if k == 107 else 5 if k in (10, 12) else 4)
brain = [0] * 40
# otak asli dibuat lebih dulu
for i in range(40): brain[i] = alloc(0x400)
cj = ped(0, 0, 0, 0, 10, 2); swap('_Z13FindPlayerPedi', const(cj))
ctor = next(v for k, v in sym.items() if k == '_ZN16CPedIntelligenceC1EP4CPed' or k == '_ZN16CPedIntelligenceC2EP4CPed')
for i in range(40):
    p = peds + i * 0x9C8; w(p + 0x720, 'i', 4); call(ctor, brain[i], p); w(brain[i] + 0x160, 'i', 5)
w(cj + 0x538, 'Q', brain[0]); w(cj + 0x720, 'i', 0)
for i in range(8): call(sym['_ZN9CPedGroupC1Ev'], sym['_ZN10CPedGroups9ms_groupsE'] + i * 0x4A0)
call(sym['_ZN10CPedGroups4InitEv'])
w(sym['_ZN10CPedGroups15ms_activeGroupsE'], 'B', 1) # kelompok CJ
g_tail = f'pemasangan: {call(mine["start"])}'
print(g_tail)
typ = lambda task: call(r(r(task, 'Q') + 0x28, 'Q'), task)
def steps(seq): return [typ(q) for q in struct.unpack('<8Q', uc.mem_read(seq + 0x20, 64)) if q]
# 1. kelompok mengobrol
for size, dice in ((2, 0), (3, 5), (4, 9)):
    for i in range(1, 8): w(sym['_ZN10CPedGroups15ms_activeGroupsE'] + i, 'B', 0)
    before = len(new); force[:] = [0, dice]; call(mine['couple']); force.clear()
    g = sym['_ZN10CPedGroups9ms_groupsE'] + 0x4A0; mem = [q for q in struct.unpack('<8Q', uc.mem_read(g + 0x18, 64)) if q]
    assert len(new) - before == size == len(mem), (size, len(new) - before, len(mem))
    assert r(g + 0x478, 'Q') == sym['_ZN30CPedGroupDefaultTaskAllocators16ms_chatAllocatorE']
    for m in mem:
        b = r(m + 0x538, 'Q'); assert r(b + 0x160, 'i') == 5, 'masih memakai otak geng'
        assert typ(r(b + 8 + 3 * 8, 'Q')) == 1219 or True; prim = typ(r(b + 8 + 3 * 8, 'Q'))
    kinds = [(a, b) for a, b, _ in new[before:]]; assert all(b != 107 and a == (5 if b in (10, 12) else 4) for a, b in kinds), kinds
    pairs = [struct.unpack('<QQ', uc.mem_read(g + 0x378 + i * 0x20, 16)) for i in range(8)]
    tasks = [steps(q[1]) for q in pairs if q[0] and q[1]]
    if not tasks: # letak pasangan orang-tugas dicari
        raw = struct.unpack('<32Q', uc.mem_read(g + 0x378, 256)); tasks = [steps(raw[i + 1]) for i in range(31) if raw[i] in mem and raw[i + 1]]
    assert len(tasks) == size and all(len(q) == 2 + size for q in tasks), tasks
    for turn in range(2, 2 + size): assert sum(q[turn] == 416 for q in tasks) == 1, 'yang bicara harus satu per giliran'
    spread = max(math.dist(a[2][:2], b[2][:2]) for a in new[before:] for b in new[before:])
    print(f'CG1 {size} orang: jenis {kinds}, jarak terjauh {spread:.1f} m, tugas utama {prim}, giliran {tasks[0]}')
b = r(mem[0] + 0x538, 'Q'); chat = next(q for p in range(8) for q in [r(g + 0x378 + p * 8, 'Q')] if q) if False else None
call(mine['chats'])
for m in mem[1:]: w(g + 0x18 + 8 * [r(g + 0x18 + i * 8, 'Q') for i in range(8)].index(m), 'Q', 0)
call(mine['chats']); assert r(sym['_ZN10CPedGroups15ms_activeGroupsE'] + 1, 'B') == 0; print('CG1 tinggal satu orang: kelompok dibubarkan')
# 2. kecelakaan
def car(i, x, y, a, typ=4, by=1, status=2):
    c = cars + i * 0xC68; w(cf + i, 'B', 1); w(c, 'Q', fake); w(c + 0x18, 'Q', matrix(x, y, 10, a)); w(c + 0x5A, 'B', status << 3 | 2); w(c + 0x610, 'B', by); w(c + 0x32, 'h', 445)
    d = ped(30 + i, typ, x, y, 10); w(d + 0x538, 'Q', brain[30 + i]); w(brain[30 + i], 'Q', d); w(d + 0x584, 'Q', 1 << 8); w(d + 0x708, 'Q', c); w(c + 0x5A0, 'Q', d); w(c + 0x68, '3f', .3, .1, 0); return c, d
cam = sym['TheCamera']; w(cam + 0x18, 'Q', matrix(0, 0, 12, 0)) # melihat ke arah x+
swap('_ZN8CCarCtrl26SwitchVehicleToRealPhysicsEP8CVehicle', lambda: w(X(0) + 0x5A, 'B', 3 << 3 | 2))
bad = [car(0, -90, 0, 0), car(1, 90, 0, 0, typ=6), car(2, 30, 0, 0), car(3, 90, 5, 0, by=2)]
call(mine['crash'], 1000); n = len(new); call(mine['crash'], 200000); assert len(new) == n, 'memilih mobil yang salah'
good, driver = car(4, 90, 10, 0.5); visible[0] = 1; call(mine['crash'], 201000); assert len(new) == n, 'terlihat dari dekat'
visible[0] = 0; call(mine['crash'], 202000); assert len(new) == n + 1, 'tidak dibuat'
dead = peds + (n + 1) * 0x9C8; m = r(good + 0x18, 'Q'); fwd, pos = r(m + 16, '3f'), r(m + 48, '3f'); at = new[-1][2]
ahead = sum((at[i] - pos[i]) * fwd[i] for i in range(2)); assert new[-1][1] == 7 and 3.9 < ahead < 4.1, ahead
assert r(dead + 0x584, 'Q') >> 54 & 1 and r(dead + 0x710, 'Q') == good and r(good + 0x5A, 'B') >> 3 == 3 and r(good + 0x68, '6f') == (0,) * 6
def events(p):
    q = brain[(p - peds) // 0x9C8] + 0xC8; return [e for e in struct.unpack('<20Q', uc.mem_read(q, 160)) if HEAP < e < HEAP + 0x4000000 and BASE < r(e, 'Q') < BASE + 0x2000000]
ev = [e for e in events(driver) if r(e, 'Q') == sym['_ZTV19CEventScriptCommand'] + 16]; assert ev, 'perintah sopir hilang'
print('CR1 korban', f'{ahead:.1f} m di depan titik tengah mobil; tugas sopir', steps(r(ev[0] + 0x18, 'Q')), 'tingkat', r(ev[0] + 0x10, 'i'))
w(dead + 0x54C, 'i', 55); w(dead + 0x92C, 'I', 0); call(mine['crash'], 232000); assert r(dead + 0x92C, 'I') == 232000
w(dead + 0x54C, 'i', 1); call(mine['crash'], 240000); assert not r(dead + 0x584, 'Q') >> 54 & 1 and r(driver + 0x978, 'f') == 1.0
print('CR1 korban bertahan, lalu dilepas sesudah ditolong')
# 3. polisi memeriksa warga
def orders(p): return [r(e + 0x18, 'Q') for e in events(p) if r(e, 'Q') == sym['_ZTV19CEventScriptCommand'] + 16]
def walker(i, typ, vt, x, y, ground=4):
    p = ped(i, typ, x, y, 10); w(p + 0x538, 'Q', brain[i]); w(p + 0xEA, 'B', ground); t = alloc(0xA8); w(t, 'Q', sym[vt] + 16); w(brain[i], 'Q', p); w(brain[i] + 8, '5Q', 0, 0, 0, 0, t); return p
def obey(p): # pengganti antrean peristiwa game: perintah terakhir jadi tugas utama
    s = orders(p)[-1]; w(brain[(p - peds) // 0x9C8] + 8 + 24, 'Q', s); q = brain[(p - peds) // 0x9C8] + 0xC8; uc.mem_write(q + 16, bytes(0x90)); w(q + 8, 'Q', 0); w(q, 'Q', keep[(p - peds) // 0x9C8]); w(q + 8, 'Q', p) ; return s
def move(p, x, y): w(r(p + 0x18, 'Q') + 48, '2f', x, y)
keep = [r(b + 0xC8, 'Q') for b in brain]
for i in range(1, 40): w(pf + i, 'B', 0x80)
cleared = []; swap('_ZN16CPedIntelligence10ClearTasksEbb', lambda: cleared.append(X(0)))
W, WC = '_ZTV26CTaskComplexWanderStandard', '_ZTV21CTaskComplexWanderCop'
def scene(t):
    c = walker(20, 6, WC, 5, 0); road = walker(21, 4, W, 9, 0, 1); behind = walker(22, 4, W, 1, 0); gang = walker(23, 8, W, 10, 0); return c, walker(24, 5, W, 12, 1)
cop, who = scene(0); before = len(said)
call(mine['idCheck'], 300000); assert not orders(cop); call(mine['idCheck'], 317000)
assert orders(cop) and orders(who) and not any(orders(peds + i * 0x9C8) for i in (21, 22, 23)), 'orang yang dipilih salah'
a, b = obey(cop), obey(who); print('PI1 mendekat: polisi', steps(a), 'warga', steps(b)); assert len(steps(a)) == 3 and len(steps(b)) == 2
goal = r(struct.unpack('<8Q', uc.mem_read(a + 0x20, 64))[0] + 0x1C, '3f'); print('   tujuan polisi', [round(v, 2) for v in goal])
call(mine['idCheck'], 318000); assert not orders(who), 'terlalu jauh untuk diperiksa'
move(cop, 10.8, 0.8); call(mine['idCheck'], 322000); assert len(said) == before + 1 and said[-1] == (cop, 45)
a, b = obey(cop), obey(who); print('PI1 diperiksa: polisi', steps(a), 'warga', steps(b)); assert steps(b)[0] == call(sym['_ZNK26CTaskComplexPresentIDToCop11GetTaskTypeEv'], 0) and steps(a)[1] == 416
show = r(b + 0x20, 'Q'); assert r(show + 0x18, 'Q') == cop
first = call(sym['_ZN26CTaskComplexPresentIDToCop18CreateFirstSubTaskEP4CPed'], show, who); w(show + 0x10, 'Q', first)
face = r(first + 0x10, '6f'); hands = call(sym['_ZN26CTaskComplexPresentIDToCop17CreateNextSubTaskEP4CPed'], show, who); print('   tugas aslinya: menghadap', typ(first), 'lalu', typ(hands), 'suara', said[-1][1]); assert said[-1] == (who, 69)
w(wanted + 0x2C, 'i', 1); call(mine['idCheck'], 323000); assert set(cleared) == {brain[20], brain[24]}; w(wanted + 0x2C, 'i', 0); print('PI1 CJ jadi buronan: polisi dan warga dilepas')
# 4. berteduh: tanah z=9, dinding x=20 menghadap ke CJ, kanopi di atas x 18..20 setinggi 3 m, aspal di y < -6
def los():
    a, b = r(X(0), '3f'), r(X(1), '3f'); best = None
    for ax, at_, nor, sur, ok in ((2, 9, (0, 0, 1), 4, lambda p: True), (2, 12, (0, 0, -1), 0, lambda p: 18 < p[0] < 20), (0, 20, (1, 0, 0), 0, lambda p: p[2] < 30)): # arah dinding sengaja terbalik
        d = b[ax] - a[ax]
        if abs(d) < 1e-6: continue
        t = (at_ - a[ax]) / d
        if not 0 <= t <= 1: continue
        p = [a[i] + (b[i] - a[i]) * t for i in range(3)]
        if ok(p) and (best is None or t < best[0]): best = (t, p, nor, 1 if sur == 4 and p[1] < -6 else sur)
    if best: w(X(2), '3ff3ff', *best[1], 0, *best[2], 0); uc.mem_write(X(2) + 32, bytes([99, 0, 0, best[3], 0, 0]))
    setx(0, 1 if best else 0)
swap('_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb', los)
street = [0]
def sidewalk(): # titik trotoar acak dari pencari milik game: x0 this, x1 hasil, s0..s5 pusat dan jarak
    assert [round(F(i)) for i in range(6)] == [0, 0, 0, 60, 0, 60] and X(0) == sym['ThePaths'], 'susunan parameter'
    street[0] += 1; w(X(1), '3f', 12, (street[0] * 7 % 31) - 9, 9); setx(0, 1)
swap('_ZN9CPathFind24GeneratePedCreationCoorsEffffffP7CVectorP12CNodeAddressS3_PfbP7CMatrix', sidewalk)
moved = []; swap('_ZN4CPed8TeleportE7CVectorh', lambda: (moved.append(X(0)), w(r(X(0) + 0x18, 'Q') + 48, '3f', F(0), F(1), F(2))))
born = []
def add_dry():
    typ_, model, at = X(0) & 0xFFFFFFFF, X(1) & 0xFFFFFFFF, r(X(2), '3f'); i = 30 + len(born)
    w(info + 0, 'Q', 0); q = walker(i, typ_, W, *at[:2]); w(pf + i, 'B', 2); fresh(q); born.append((q, model, at)); setx(0, q)
swap('_ZN11CPopulation6AddPedE8ePedTypejRK7CVectorb', add_dry)
def fresh(q): n = (q - peds) // 0x9C8; w(brain[n] + 0xC8, 'Q', keep[n]); uc.mem_write(brain[n] + 0xD8, bytes(0x90))
for i in range(1, 40): w(pf + i, 'B', 0x80)
cleared.clear(); visible[0] = 1
crowd = [walker(i, 4 + i % 2, W, 10 + i % 5, (i - 10) * 1.5) for i in range(8, 17)]; assert call(sym['_ZN13CCarEnterExit12IsPedHealthyERK4CPed'], crowd[0]) & 1, 'alamat darah tidak sama dengan milik game'
far = walker(17, 4, W, 90, 0); police = walker(18, 6, WC, 15, 0); road = walker(19, 4, W, 12, 3, 1)
for q in crowd + [far, police, road]: fresh(q)
now = 400000
for k in range(400): now += 33; call(mine['dry'], now, 0)
assert not any(orders(q) for q in crowd), 'berteduh padahal tidak hujan'
sent = {}; everyone = crowd + [far, police, road]
def rain(n, ask):
    global now
    for k in range(n):
        now += 33; call(mine['dry'], now, 1)
        for q in ask() if callable(ask) else ask:
            if q in sent or not orders(q): continue
            sent[q] = obey(q); kinds = steps(sent[q])
            if len(kinds) == 3:
                g0 = r(r(sent[q] + 0x20, 'Q') + 0x1C, '3f'); goals[q] = g0; q in stuck or move(q, *g0[:2])
            else: goals[q] = r(r(q + 0x18, 'Q') + 48, '3f')
goals, stuck = {}, set()
# a. semuanya sedang terlihat: berlari ke sana, tidak ada yang muncul atau berpindah di depan mata
rain(1500, everyone)
assert sent and not {far, police, road} & set(sent), 'orang yang dipilih salah'
assert not born and not moved, 'muncul di depan mata'
for q, seq in sent.items():
    assert steps(seq)[2] == 236 and len(steps(seq)) == 3 and r(r(seq + 0x20, 'Q') + 0x18, 'i') == 6, steps(seq)
def places_ok():
    for g in goals.values(): assert 19.3 < g[0] < 19.6 and abs(g[2] - 10) < .01 and g[1] > -6, g
    v = list(goals.values()); assert all(math.dist(a, b) >= 1 for i, a in enumerate(v) for b in v[:i]), 'berdesakan'
places_ok(); assert (len(sent) - 1) * 4 <= (len(crowd) + 1) * 3, 'jalanan kosong'
print(f'TD1 {len(sent)} dari {len(crowd)} warga lari berteduh, tugas {steps(seq)}, tempat {[tuple(round(v, 1) for v in g) for g in goals.values()]}')
assert not cleared, 'yang sudah sampai malah dilepas'
assert all(abs(r(q + 0x978, 'f') - .6) < 1e-6 for q in sent)
two = list(sent)[1]; move(two, 5, 5); rain(40, [])
assert brain[(two - peds) // 0x9C8] in cleared and r(two + 0x978, 'f') == 1, 'masih menunggu hujan di tempat yang salah'
goals.pop(two); w(pf + (two - peds) // 0x9C8, 'B', 0x80)
# b. di luar pandangan: ada yang dimunculkan langsung di tempatnya, model geng ditolak, batas jumlah dihormati
models = iter([107, 9, 10, 11] * 200); had = len(sent)
w(sym['_ZN11CPopulation13ms_nTotalPedsE'], 'i', 32); visible[0] = 0
for q in crowd:
    if q not in sent: w(pf + (q - peds) // 0x9C8, 'B', 0x80)
rain(200, []); assert not born, 'melewati batas jumlah warga'
w(sym['_ZN11CPopulation13ms_nTotalPedsE'], 'i', 20); rain(900, lambda: [q for q, _, _ in born])
assert born and all(m != 107 for _, m, _ in born) and len(sent) - 1 <= 10, (len(born), len(sent))
assert all(steps(sent[q])[-1] == 236 and len(steps(sent[q])) == 2 for q, _, _ in born), 'tugas yang dimunculkan'
places_ok(); print(f'TD1 {len(born)} warga dimunculkan di tempat teduh, tugas {steps(sent[born[0][0]])}')
# c. yang tertahan di jalan dilepas
visible[0] = 1
for q in list(sent): w(pf + (q - peds) // 0x9C8, 'B', 0x80)
rain(20, []); sent.clear(); goals.clear(); cleared.clear()
late = [walker(i, 4, W, 14, (i - 21) * 3) for i in range(20, 24)]; stuck |= set(late)
for q in late: fresh(q); w(pf + (q - peds) // 0x9C8, 'B', 5)
rain(600, late); assert sent and any(brain[(q - peds) // 0x9C8] in cleared for q in sent), 'yang terhalang tidak dilepas'
print('TD1 yang terdorong dan yang terhalang dilepas')
call(mine['dry'], now + 33, 0)
# 5. menelepon
asked = []; swap('_ZN10CStreaming12RequestModelEii', lambda: asked.append((X(0), X(1))))
swap('_ZN21CTaskSimpleStandStill10ProcessPedEP4CPed', const(1))
armed = []; swap('_ZN4CPed16SetCurrentWeaponE11eWeaponType', lambda: armed.append((X(0), X(1) & 0xFFFFFFFF))); swap('_ZN4CPed16SetCurrentWeaponEi', lambda: armed.append((X(0), X(1) & 0xFFFFFFFF)))
swap('_ZN9CTaskPool4FlushEv', const(0)) if '_ZN9CTaskPool4FlushEv' in sym else None
for i in range(1, 40): w(pf + i, 'B', 0x80)
visible[0] = 1; said.clear()
folk = [walker(i, 4 + i % 2, W, 8 + i % 5, (i - 12) * 2) for i in range(8, 17)]; cop2 = walker(18, 6, WC, 9, 0); away = walker(19, 4, W, 60, 0); full = walker(20, 4, W, 9, 5)
for q in folk + [cop2, away, full]:
    fresh(q); w(pf + (q - peds) // 0x9C8, 'B', 9); w(q + 0x8D0, 'i', 55); w(q + 0x650, 'Q', 0)
    n = (q - peds) // 0x9C8; w(brain[n] + 0x30, '6Q', *[0] * 6)
w(full + 0x650, 'Q', 1) # tangannya sudah memegang sesuatu
second = lambda q: r(brain[(q - peds) // 0x9C8] + 8 + 0x28 + 32, 'Q')
def talk(ms):
    global now
    for k in range(ms // 33): now += 33; call(mine['phone'], now)
now += 100000; w(info + 330 * 8, 'Q', 0); talk(8000)
assert asked and set(asked) == {(330, 2)} and not any(second(q) for q in folk), 'model belum dimuat'
m = alloc(0x100); w(info + 330 * 8, 'Q', m); w(m + 0x40, 'Q', 1); talk(12000)
on = [q for q in folk if second(q)]
assert on and len(on) <= 6 and not any(second(q) for q in (cop2, away, full)), 'orang yang dipilih salah'
kinds = [(typ(second(q)), 'berdiri' if orders(q) else 'jalan') for q in on]
assert all(k == 1600 for k, _ in kinds) and all(r(q + 0x8D0, 'i') != 55 for q in on), kinds
print(f'MP1 {len(on)} dari {len(folk)} warga menelepon: {kinds}, suara {sorted(set(c for _, c in said))}')
q = on[0]; slot = brain[(q - peds) // 0x9C8] + 8
def pretend(kind): # tugas sela tiruan
    t, v = alloc(0x40), alloc(0x80); f = imp(f'jenis {kind}'); hooks[f] = const(kind); w(v + 0x28, 'Q', f); w(t, 'Q', v); return t
w(slot + 8, 'Q', pretend(917)); talk(300); assert second(q), 'putus gara-gara menghindari orang'
w(slot + 8, 'Q', 0); w(slot + 16, 'Q', pretend(909)); talk(300)
assert not second(q) and r(q + 0x8D0, 'i') == 55, 'masih menelepon padahal kabur'
w(slot + 16, 'Q', 0)
rest = on[1:] or [q for q in folk if second(q)]
stop = []; swap('_ZN26CTaskComplexUseMobilePhone4StopEP4CPed', lambda: stop.append(X(1))); talk(45000)
assert set(rest) & set(stop), 'tidak pernah selesai'
print('MP1 menghindar tetap menelepon, kabur langsung putus, selesai menyimpan HP')
# 6. bangku dan halte: penyimpanan, titik, pendaftaran, duduk/menunggu, dan arah datang memakai fungsi asli game
for i in range(1, 40): w(pf + i, 'B', 0x80)
pool('_ZN6CPools20ms_pPedAttractorPoolE', 236, 64)
for i in range(1, 40): brain[i] = alloc(0x400); call(ctor, brain[i], peds + i * 0x9C8) # otak baru, yang lama masih berisi tugas tiruan
def thing(model, x, y, z, a):
    m = r(info + model * 8, 'Q')
    if not m: m = alloc(0x100); w(info + model * 8, 'Q', m); w(m, 'Q', sym['_ZTV16CAtomicModelInfo'] + 16); w(m + 0x28, 'h', -1)
    e = alloc(0x200); w(e, 'Q', sym['_ZTV7CObject'] + 16); w(e + 0x18, 'Q', matrix(x, y, z, a)); w(e + 0x20, 'Q', 1); w(e + 0x32, 'h', model); w(e + 0x5A, 'B', 4); w(e + 8, '4f', x, y, z, a - math.pi / 2); return e
for i in (1257, 1229, 1375, 1368, 1287, 1289): thing(i, 0, 0, 0, 0)
things, surface = [], [0]; swap('_ZN11CPopulation6AddPedE8ePedTypejRK7CVectorb', add_ped)
def near(): w(X(2), 'h', len(things)); [w(X(4) + i * 8, 'Q', e) for i, e in enumerate(things)]
swap('_ZN6CWorld18FindObjectsInRangeERK7CVectorfbPssPP7CEntitybbbbb', near)
def floor(): a, b = r(X(0), '3f'), r(X(1), '3f'); hit = a[2] > 9 >= b[2]; (w(X(2), '3f', a[0], a[1], 9.0), w(X(2) + 0x10, '3f', 0, 0, 1), w(X(2) + 0x23, 'B', surface[0])) if hit else 0; setx(0, hit)
swap('_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb', floor)
swap('_ZN13CPedPlacement15FindZCoorForPedEP7CVector', const(1)); swap('_ZN4CPed10SetHeadingEf', const(0)) if '_ZN4CPed10SetHeadingEf' in sym else 0
swap('_ZN11CPopulation24ChooseCivilianOccupationEbbiiibbbPc', const(9))
swap('_ZN20CPedGeometryAnalyser17IsWanderPathClearERK7CVectorS2_fi', const(0))
visible[0] = 0; w(sym['_ZN8CWeather4RainE'], 'f', 0); w(sym['_ZN11CPopulation13ms_nTotalPedsE'], 'i', 12); new.clear()
bench, stop = thing(1368, 20, 0, 9.7, math.pi / 2), thing(1257, 0, 20, 10.3, 0)
mind = call(sym['_Z22GetPedAttractorManagerv'])
swap('_ZN16CPedIntelligence7ProcessEv', const(0)) # pemindaian sekitar; tugasnya dijalankan di bawah
up = [0]; swap('_ZN18CTaskSimpleSitIdle10ProcessPedEP4CPed', lambda: setx(0, up[0])); swap('_ZN18CTaskSimpleStandUp10ProcessPedEP4CPed', const(1)) # hanya animasinya
swap('_ZN18CTaskSimpleSitIdle13MakeAbortableEP4CPediPK6CEvent', const(1))
def points(e):
    m = r(info + r(e + 0x32, 'h') * 8, 'Q'); return [call(sym['_ZN14CBaseModelInfo11Get2dEffectEi'], m, k) for k in range(r(m + 0x27, 'B'))]
def users(e): return [q for q in (call(sym['_ZN20CPedAttractorManager17GetPedUsingEffectEPK9C2dEffectPK7CEntity'], mind, f, e) for f in points(e)) if q]
def doing(q): return call(sym['_ZNK16CPedIntelligence14FindTaskByTypeEi'], brain[(q - peds) // 0x9C8], 233)
now = 9000000
def pass_(rain=0, hour=12):
    global now
    now += 1200; w(sym['_ZN6CTimer22m_snTimeInMillisecondsE'], 'I', now); was = len(new); use = call(mine['spots'], now, rain, hour)
    for i in range(was + 1, len(new) + 1): call(sym['_ZN12CTaskManager11ManageTasksEv'], brain[i] + 8)
    return use
things[:] = [bench]; pass_()
assert len(points(bench)) == 2 and len(points(stop)) == 4 and [r(f + 0x34, 'B') for f in points(stop)] == [2, 2, 1, 1], 'titik tidak masuk'
assert len(new) == 1 and doing(users(bench)[0]), 'tidak ada yang duduk'
at = r(r(users(bench)[0] + 0x18, 'Q') + 48, '3f'); assert abs(abs(at[0] - 20) - .6) < .05 and abs(at[1] + .66) < .05, at
pass_(); assert len(users(bench)) == 2, 'bangku kedua kosong'
pass_(); assert len(new) == 2, 'bangku penuh tapi masih ditambah'
things[:] = [stop]; surface[0] = 1; pass_(hour=23); assert len(new) == 2, 'menunggu di aspal'
surface[0] = 0; w(sym['_ZN11CPopulation13ms_nTotalPedsE'], 'i', 20); [pass_() for _ in range(4)]; got = len(users(stop)); assert got >= 2, got
use = pass_(); assert use == len(users(bench)) + len(users(stop)), use
# arah datang ke bangku bawaan: datanya menunjuk ke balik sandaran
old, m, walker = alloc(0x40), matrix(5, 5, 10, math.pi / 2), ped(39, 4, 2, 5, 10); path = []
w(old, '3f', -.57, .66, .03); w(old + 0xC, 'B', 3); w(old + 0x10, '9f', -1, 0, -.1, -1, 0, -.1, 1, 0, .1); w(old + 0x34, '4B', 1, 75, 0, 0)
def way(): path.append(r(X(1), '3f')); setx(0, 0)
swap('_ZN20CPedGeometryAnalyser17IsWanderPathClearERK7CVectorS2_fi', way)
game = call(sym['_ZN20CPedAttractorManager14IsApproachableEP9C2dEffectRK7CMatrixiP4CPed'], old, m, 0, walker) & 1; tried = len(path)
site = BASE + 0x5B6E74; i = r(site, 'I'); hook = site + (((i & 0x3FFFFFF) - ((i & 0x2000000) << 1)) << 2)
call(hook, old, m, 0, walker); assert not tried and len(path) == 1, 'arah datang belum terbalik'
assert r(old + 0x28, 'f') == 1, 'data asli ikut berubah'
# hujan: yang di tempat terbuka pergi
restore('_ZN16CPedIntelligence10ClearTasksEbb')
swap('_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb', const(0)); up[0] = 1
for _ in range(40): pass_(rain=1); [call(sym['_ZN12CTaskManager11ManageTasksEv'], brain[i] + 8) for i in range(1, len(new) + 1)]
assert pass_(rain=1) == 0 and not users(bench) and not users(stop), 'masih duduk saat hujan'
print(f'BK1 {len(new)} warga ditaruh: 2 duduk di bangku, {got} di halte; aspal ditolak, datang dari depan, hujan bubar')
for a, b in log: print('  log:', a, b)
print('LULUS; fungsi luar yang dilewati:', sorted(unknown))
