#!/usr/bin/env python3
"""Uji AP1 (FixPatch): fungsi asli libGTASA.so 2.10 arm64 dijalankan di Unicorn, dengan data jalan asli.
pip install unicorn pyelftools; python3 test_rail.py libGTASA.so folder/Paths clang [benih ...]
Yang asli: JoinCarWithRoadSystem, SwitchVehicleToRealPhysics, UpdateCarAI, SteerAICarWithPhysics, UpdateCarOnRails, PickNextNode*, CCurves.
Tiap 25 detik mobilnya disenggol. Yang tiruan: tabrakan, lampu lalu lintas, mobil/orang lain, dan fisika (sepeda sederhana)."""
import sys, os, struct, math, random, subprocess, tempfile
from elftools.elf.elffile import ELFFile
from unicorn import *
from unicorn.arm64_const import *
LIB, PATHS, CLANG = sys.argv[1:4]
SEEDS = [int(x) for x in sys.argv[4:]] or list(range(1, 9))
HERE = os.path.dirname(os.path.abspath(__file__))
BASE, STUB, STACK, HEAP, TEST, END = 0x10000000, 0x40000000, 0x50000000, 0x60000000, 0x48000000, 0x4F000000
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
uc.mem_map(BASE, 0x2000000); uc.mem_map(STUB, 0x100000); uc.mem_map(STACK, 0x100000); uc.mem_map(HEAP, 0x4000000); uc.mem_map(TEST, 0x100000); uc.mem_map(END, 0x1000)
uc.reg_write(UC_ARM64_REG_CPACR_EL1, 3 << 20)
sym, imports = {}, {}
def imp(name):
    return imports.setdefault(name, STUB + len(imports) * 16)
def load(path, base, extern=None):
    e = ELFFile(open(path, 'rb')); out = {}
    for s in e.iter_segments():
        if s['p_type'] == 'PT_LOAD': uc.mem_write(base + s['p_vaddr'], s.data())
    dyn = e.get_section_by_name('.dynsym'); L = list(dyn.iter_symbols())
    for s in L:
        if s['st_shndx'] != 'SHN_UNDEF': out[s.name] = base + s['st_value']
    for n in ('.rela.dyn', '.rela.plt'):
        r = e.get_section_by_name(n)
        if not r: continue
        for x in r.iter_relocations():
            t = x['r_info_type']; at = base + x['r_offset']
            if t == 1027: v = base + x['r_addend']
            else:
                nm = L[x['r_info_sym']].name
                v = (out.get(nm) or (extern or {}).get(nm) or imp(nm)) + x['r_addend']
            uc.mem_write(at, struct.pack('<Q', v & (2**64 - 1)))
    return out
sym = load(LIB, BASE)
rng = random.Random()
def sreg(i): return UC_ARM64_REG_S0 + i
def f32(i): return struct.unpack('<f', struct.pack('<I', uc.reg_read(sreg(i))))[0]
def setf(i, v): uc.reg_write(sreg(i), struct.unpack('<I', struct.pack('<f', v))[0])
unknown = set()
def on_stub(u, addr, size, d):
    if (addr - STUB) % 16: return
    name = names[addr]
    one = {'sinf': math.sin, 'cosf': math.cos, 'atanf': math.atan, 'sqrtf': math.sqrt, 'acosf': math.acos, 'asinf': math.asin, 'tanf': math.tan, 'floorf': math.floor}
    if name in one: setf(0, one[name](f32(0)))
    elif name == 'atan2f': setf(0, math.atan2(f32(0), f32(1)))
    elif name in ('rand', 'lrand48'): u.reg_write(UC_ARM64_REG_X0, rng.getrandbits(31))
    elif name == 'tinggi mobil': setf(0, 0.7)
    elif name == 'memset': u.mem_write(u.reg_read(UC_ARM64_REG_X0), bytes([u.reg_read(UC_ARM64_REG_X1) & 255]) * u.reg_read(UC_ARM64_REG_X2))
    else: unknown.add(name); u.reg_write(UC_ARM64_REG_X0, 0)
    u.reg_write(UC_ARM64_REG_PC, u.reg_read(UC_ARM64_REG_LR))
def patch(name, *code): uc.mem_write(sym[name], b''.join(struct.pack('<I', c) for c in code))
RET, ZERO = 0xD65F03C0, 0x52800000
for n in list(sym):  # semua yang menyentuh dunia: "tidak ada apa-apa"
    if any(k in n for k in ('ShouldCarStopForLight', 'ShouldCarStopForBridge', 'IsStoredPolyStillValidVerticalLine', '6CWorld19ProcessVerticalLine', 'UpdateLightingFromStoredPolys',
        '13FindPlayerPedEi', 'PlayCarHorn', 'NumLawEnf', '19FindPlayerWanted')) and sym[n] - BASE < 0x700000 and n.startswith('_Z') and 'E' in n:
        patch(n, ZERO, RET)
# batas kecepatan tanpa lalu lintas = jelajah * pengali
patch('_ZN8CCarCtrl35FindMaximumSpeedForThisCarInTrafficEP8CVehicle', 0x39540008, 0x1E230100, 0xBD450401, 0x1E210800, RET)
heap = [HEAP]
def alloc(data):
    a = heap[0]; heap[0] += (len(data) + 31) & ~15; uc.mem_write(a, bytes(data)); return a
def w(a, fmt, *v): uc.mem_write(a, struct.pack('<' + fmt, *v))
def r(a, fmt): return struct.unpack('<' + fmt, uc.mem_read(a, struct.calcsize('<' + fmt)))
TP = sym['ThePaths']
nodes = {}
for k in range(64):
    b = open(f'{PATHS}/NODES{k}.DAT', 'rb').read(); h = struct.unpack('<5i', b[:20]); p = 20
    w(TP + 0x1FC8 + k * 4, 'i', h[0]); w(TP + 0x20E8 + k * 4, 'i', h[1])
    n = bytearray(h[0] * 40 + 40)
    for i in range(h[0]): n[i * 40 + 16:i * 40 + 36] = b[p + i * 28 + 8:p + i * 28 + 28]
    nodes[k] = [struct.unpack_from('<hhh', n, i * 40 + 16) + (n[i * 40 + 0x20],) for i in range(h[1])]
    p += h[0] * 28; w(TP + 0x1008 + k * 8, 'Q', alloc(n))
    w(TP + 0x1248 + k * 8, 'Q', alloc(b[p:p + h[3] * 14])); p += h[3] * 14
    if h[4]:
        w(TP + 0x1488 + k * 8, 'Q', alloc(b[p:p + (h[4] + 192) * 4])); p += (h[4] + 192) * 4
        w(TP + 0x1B48 + k * 8, 'Q', alloc(b[p:p + h[4] * 2])); p += h[4] * 2
        w(TP + 0x16C8 + k * 8, 'Q', alloc(b[p:p + h[4] + 192]))
# potongan FixPatch yang diuji
t = tempfile.mkdtemp(); src = f'''#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "{HERE}/../../In-App/LimitAdjustment/src/fix/autopilot_rail.inc"
__attribute__((visibility("default"))) int board(const char* p, char* c, const float* m, float* o, int now, void* f, void* g) {{ *(void**)&g_apCurve = f; *(void**)&g_apModify = g; return ApBoard(p, c, m, o[0], o[1], now, o + 2); }}'''
open(t + '/t.c', 'w').write(src)
subprocess.check_call([CLANG, '--target=aarch64-linux-android24', '-O2', '-fPIC', '-shared', '-nostdlib', '-fno-math-errno', '-fuse-ld=lld', '-Wall', t + '/t.c', '-o', t + '/t.so'])
tsym = load(t + '/t.so', TEST)
HEIGHT = imp('tinggi mobil'); names = {v: k for k, v in imports.items()}
uc.mem_write(STUB, struct.pack('<I', RET) * 0x40000)
uc.hook_add(UC_HOOK_CODE, on_stub, begin=STUB, end=STUB + 0xFFFFF)
def call(a, *args):
    uc.reg_write(UC_ARM64_REG_SP, STACK + 0xF0000); uc.reg_write(UC_ARM64_REG_LR, END)
    for i, v in enumerate(args): uc.reg_write(UC_ARM64_REG_X0 + i, v)
    try: uc.emu_start(a, END, count=3000000)
    except UcError as e: sys.exit(f'emulator: {e} pc={uc.reg_read(UC_ARM64_REG_PC) - BASE:x} lr={uc.reg_read(UC_ARM64_REG_LR) - BASE:x}')
    assert uc.reg_read(UC_ARM64_REG_PC) == END, 'terlalu lama'
    return uc.reg_read(UC_ARM64_REG_X0)
P = '_ZN8CCarCtrl'
F = {k: sym[v] for k, v in dict(join=P + '21JoinCarWithRoadSystemEP8CVehicle', real=P + '26SwitchVehicleToRealPhysicsEP8CVehicle', rails=P + '16UpdateCarOnRailsEP8CVehicle',
     steer=P + '21SteerAICarWithPhysicsEP8CVehicle', ai='_ZN6CCarAI11UpdateCarAIEP8CVehicle', curve='_ZN7CCurves14CalcCurvePointERK7CVectorS2_S2_S2_fiRS0_S3_', modify='_ZN10CAutoPilot11ModifySpeedEf').items()}
HL = 2.4
model = alloc(bytes(0x400)); col = alloc(struct.pack('<10f', -1, -HL, -.7, 1, HL, .8, 0, 0, 0, 3) + bytes(64)); w(model + 0x30, 'Q', col)
w([v for k, v in sym.items() if k == '_ZN10CModelInfo16ms_modelInfoPtrsE'][0] + 445 * 8, 'Q', model)
MS, STEP, FRAME, PREV = (sym['_ZN6CTimer' + x] for x in ('22m_snTimeInMillisecondsE', '12ms_fTimeStepE', '14m_FrameCounterE', '30m_snPreviousTimeInMillisecondsE'))
car, mat, box = alloc(bytes(0xD00)), alloc(bytes(0x80)), alloc(bytes(64))
cj = alloc(bytes(0x9C8)); w(cj + 0x548, 'B', 2)  # CJ dibuat skrip
vtab = alloc(struct.pack('<Q', HEIGHT) * 128)
player = [k for k in sym if k.startswith('_Z17FindPlayerVehicle')]
for n in player: patch(n, 0x58000040, RET, car & 0xFFFFFFFF, car >> 32)
def setm(x, y, z, a):
    c, s = math.cos(a), math.sin(a); w(mat, '16f', s, -c, 0, 0, c, s, 0, 0, 0, 0, 1, 0, x, y, z, 1)
def run(seed, minutes=2, fps=60, show=False):
    rng.seed(seed); uc.mem_write(car, bytes(0xD00))
    while True:
        k = rng.randrange(64)
        if not nodes[k]: continue
        n = rng.choice(nodes[k])
        if not (n[3] & 0xB0) and n[3] & 15 >= 2: break
    x, y, z, a = n[0] / 8 + rng.uniform(-6, 6), n[1] / 8 + rng.uniform(-6, 6), n[2] / 8 + 1, rng.uniform(-3.14, 3.14)
    setm(x, y, z, a); w(car, 'Q', vtab); w(car + 0x18, 'Q', mat); w(car + 0x5A, 'B', 2); w(car + 0x32, 'h', 445); w(car + 0x30, 'H', rng.randrange(65536)); w(car + 0x560, 'b', -1); w(car + 0x610, 'B', 1); w(car + 0x5EF, 'b', -1)
    w(car + 0x510, 'b', 5); w(car + 0x5A0, 'Q', cj); w(car + 0xB0, 'f', 1600)
    ms = 100000 + seed; v = 0.0; w(MS, 'I', ms); w(STEP, 'f', 50 / fps)
    call(F['join'], car); cruise = rng.randrange(13, 22)
    w(car + 0x4EA, 'b', 1); w(car + 0x4E9, 'b', 0); w(car + 0x500, 'B', cruise); w(car + 0x4F8, 'f', cruise); w(car + 0x504, 'f', 1.0)
    call(F['real'], car); since = ms; on = 0; first = None; worst = 0; turn = 0; dist = 0; boards = []; drops = 0; missed = 0; acc = 0.0
    for fr in range(int(minutes * 60 * fps)):
        acc += 1000 / fps; d = int(acc); acc -= d; w(PREV, 'I', ms); ms += d; w(MS, 'I', ms); w(FRAME, 'I', fr)
        st = r(car + 0x5A, 'B')[0] >> 3
        if st == 3:
            if on: drops += 1; on = 0; since = ms
            if ms - since >= 1000 and not r(car + 0x4EB, 'b')[0] and not r(car + 0x50C, 'B')[0] & 1:
                near = min(0.15 + (ms - since - 1000) * 1e-4, 0.8); w(box, '3f', HL * .95, near, 0)
                if call(tsym['board'], TP, car, mat, box, ms, F['curve'], F['modify']) & 1:
                    st = 2; on = 1; missed = r(box + 8, 'f')[0]; boards.append(missed); first = first if first is not None else (ms - 100000 - seed) / 1000
        if st == 2 and fr % (25 * fps) == 25 * fps - 1: # disenggol: gamenya memindahkan ke fisika
            call(F['real'], car); x += rng.uniform(-.8, .8); y += rng.uniform(-.8, .8); a += rng.uniform(-.3, .3); v *= .5; setm(x, y, z, a); w(car + 0x68, '3f', math.cos(a) * v / 50, math.sin(a) * v / 50, 0); st = 3; on = 0; drops += 1; since = ms
        ox, oy = x, y; oa = a; call(F['ai'], car)
        if st == 2:
            call(F['rails'], car); m = r(mat, '16f'); x, y = m[12], m[13]; a = math.atan2(m[5], m[4]); mv = r(car + 0x68, '2f'); v = math.hypot(*mv) * 50
            if r(car + 0x5A, 'B')[0] >> 3 != 2: continue
            j = math.hypot(x - ox, y - oy) - r(car + 0x4F8, 'f')[0] * 50 / 60 / 50 * (50 / fps) * 1.35 - (missed if boards and missed else 0); missed = 0
            if j > worst: worst = j
            turn = max(turn, abs((a - oa + math.pi) % (2 * math.pi) - math.pi) * fps * 57.3)
        else:
            call(F['steer'], car); s, _, g, b = r(car + 0x600, '4f')
            v += (g * 9) / fps; v = math.copysign(max(abs(v) - b * 25 / fps, 0), v) * (1 - 0.05 / fps)
            a += v * math.tan(max(-.7, min(.7, s))) / 2.9 / fps; x += math.cos(a) * v / fps; y += math.sin(a) * v / fps
            setm(x, y, z, a); w(car + 0x68, '3f', math.cos(a) * v / 50, math.sin(a) * v / 50, 0)
            w(car + 0x4DC, 'I', ms)
        dist += math.hypot(x - ox, y - oy)
        if show and fr % 30 == 0: print(f'{fr / fps:6.1f} st={st} {x:8.1f} {y:8.1f} v={v:5.1f}')
    return first, boards, drops, worst, turn, dist, r(car + 0x4EA, 'b')[0]
bad = 0
for s in SEEDS:
    for fps in (30, 60, 120):
        f, b, dr, wo, tu, di, mi = run(s, fps=fps)
        ok = f is not None and wo < 0.6 and mi == 1 and len(b) >= dr
        bad += not ok
        print(f'benih {s} {fps:3} fps: naik rel detik {f if f is None else round(f, 1)}, selisih {max(b) if b else -1:.2f} m, disenggol {dr}x naik lagi {len(b) - 1}x, loncatan {wo:.2f} m, putar {tu:.0f} der/dtk, {di / 1000:.2f} km ({di / 2 / 60 * 3.6:.0f} km/jam) {"" if ok else "PERIKSA"}')
print('fungsi luar yang diabaikan:', sorted(unknown))
print('LULUS' if not bad else f'{bad} PERIKSA')
