"""Menu preview: runs source/mihawk/gk/menu_gk.comp on the CPU (Mesa's lavapipe) over a picture and writes a PNG, so
the menu can be seen without a PS5. Pure Python (ctypes + zlib); needs libvulkan and mesa-vulkan-drivers. In WSL/Linux:
  glslangValidator -V --target-env vulkan1.1 -DPREVIEW source/mihawk/gk/menu_gk.comp -o build/menu_prev.spv
  VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json python3 tools/menu_preview.py build/menu_prev.spv       source/mihawk/font_bin.h background.png main build/menu.png
page: main | picture | patches. The rows are sample values laid out as gk_menu.h lays them out.
tools/make_banner.py uses it for the menu in the README banner."""
import ctypes as C, sys, struct, zlib, re

BOXW, BOXH, COLS, ROWS = 1472, 1088, 44, 16
TEXT, STYLE = 64, 64 + ROWS * COLS
VCOL, VCLR = STYLE + ROWS, STYLE + 2 * ROWS

# ---------------- PNG ----------------
def png_read(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n'
    i, idat, w = 8, b'', 0
    while i < len(d):
        n, t = struct.unpack('>I4s', d[i:i + 8]); body = d[i + 8:i + 8 + n]; i += 12 + n
        if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', body[:10]); assert bd == 8 and ct in (2, 6)
        elif t == b'IDAT': idat += body
    bpp = 3 if ct == 2 else 4
    raw = zlib.decompress(idat); stride = w * bpp
    out = bytearray(h * stride); prev = bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]; line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0; b = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + b) & 255
            elif f == 3: line[x] = (line[x] + ((a + b) >> 1)) & 255
            elif f == 4:
                p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        out[y * stride:(y + 1) * stride] = line; prev = line
    return w, h, bpp, out

def png_write(path, w, h, rgba):
    raw = b''.join(b'\x00' + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))
    def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
                           chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))

def background(path):
    """the picture behind the menu: used as it is at 1472 x 1088, otherwise scaled to cover the box"""
    w, h, bpp, px = png_read(path)
    s = max(BOXW / w, BOXH / h); ox = (w * s - BOXW) / 2; oy = (h * s - BOXH) / 2
    out = bytearray(BOXW * BOXH * 4)
    for y in range(BOXH):
        sy = (y + oy) / s - 0.5; iy = max(0, min(h - 2, int(sy))); fy = min(max(sy - iy, 0.0), 1.0)
        r0 = iy * w; r1 = r0 + w
        for x in range(BOXW):
            sx = (x + ox) / s - 0.5; ix = max(0, min(w - 2, int(sx))); fx = min(max(sx - ix, 0.0), 1.0)
            a = (r0 + ix) * bpp; b = a + bpp; c2 = (r1 + ix) * bpp; d = c2 + bpp
            o = (y * BOXW + x) * 4
            for k in range(3):
                v = (px[a + k] * (1 - fx) + px[b + k] * fx) * (1 - fy) + (px[c2 + k] * (1 - fx) + px[d + k] * fx) * fy
                out[o + k] = int(v + 0.5)
            out[o + 3] = 255
    return out

# ---------------- the UI buffer, as gk_menu.h builds it ----------------
def ui_buffer(font, page):
    b = bytearray(4096) + font
    struct.pack_into('<I', b, 0, 1)
    rows = {}
    def line(r, style, s, icon=0):
        t = s.encode('latin-1')[:COLS].ljust(COLS, b' ')
        b[TEXT + r * COLS:TEXT + (r + 1) * COLS] = t; b[STYLE + r] = style | (icon << 4)
    def item(r, sel, label, value, kind, icon):
        vv = len(value); col = COLS - 3 - vv
        l = ('   ' + label).ljust(col) + value
        line(r, 2 if sel else 0, l, icon); b[VCOL + r] = col; b[VCLR + r] = kind | (min(vv, 15) << 4)
    def action(r, sel, label, icon): line(r, 2 if sel else 0, '   ' + label, icon)
    line(0, 5, '    PROSPERO-SK-LSFG')
    line(2, 7, '    40 REAL  ·   80 SHOWN  ·   HDR 10-BIT')
    if page == 'main':
        line(1, 8, '          GTA VI  \xb7  2X LSFG  \xb7  v0.1.11')
        item(3, 0, 'Frame generation', 'On', 5, 1)
        item(4, 0, 'Frame rate (real / shown)', '40 / 80', 3, 2)
        item(5, 0, 'FPS lock', '40+', 4, 3)
        item(6, 0, 'Status bar', 'Off', 6, 4)
        item(7, 1, 'Character fix', 'On', 5, 5)
        action(8, 0, 'Picture  >', 6)
        action(9, 0, 'Game patches  >', 7)
        action(10, 0, 'Save and close', 8)
        line(12, 6, '      Player from the real frame (no cuts).')
        line(14, 3, '      Select       Change       Close')
        line(13, 3, '    Quick on/off: L1+R1+Options')
    elif page == 'picture':
        line(1, 8, '          PICTURE  \xb7  APPLIES AT ONCE')
        item(3, 1, 'Sharpness', 'High', 3, 9)
        item(4, 0, 'Colour', 'Vivid', 3, 10)
        item(5, 0, 'HUD from the real frame', 'On', 5, 11)
        item(6, 0, 'Camera cuts', 'On', 5, 12)
        action(8, 0, 'Back', 13)
        line(11, 6, '      AMD RCAS on real and generated frames.')
        line(13, 3, '    Quick on/off: L1+R1+Options')
        line(14, 3, '      Select       Change       Back')
    else:
        line(1, 8, '          GAME PATCHES  \xb7  NEXT LAUNCH')
        item(3, 0, 'Motion blur off', 'On', 5, 1)
        item(4, 1, 'Weather variation fix', 'On', 5, 15)
        item(5, 0, 'Performance graphics', 'Off', 6, 2)
        item(6, 0, 'XML patches', 'Apply', 1, 14)
        action(8, 0, 'Your XML patches (3)  >', 14)
        action(10, 0, 'Back', 13)
        line(11, 6, '      Restores the story-mode weather cycle.')
        line(13, 3, '    Quick on/off: L1+R1+Options')
        line(14, 3, '      Select       Change       Back')
        line(15, 4, '  Applies at the next launch (cold reboot)')
    return b

# ---------------- Vulkan (lavapipe) ----------------
vk = C.CDLL('libvulkan.so.1')
P, U32, U64 = C.c_void_p, C.c_uint32, C.c_uint64
class AppInfo(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('an', C.c_char_p), ('av', U32), ('en', C.c_char_p), ('ev', U32), ('api', U32)]
class ICI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('app', C.POINTER(AppInfo)), ('nl', U32), ('pl', P), ('ne', U32), ('pe', P)]
class DQCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('qfi', U32), ('qc', U32), ('prio', C.POINTER(C.c_float))]
class DCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('nq', U32), ('pq', C.POINTER(DQCI)), ('nl', U32), ('pl', P), ('ne', U32), ('pe', P), ('feat', P)]
class SMCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('size', C.c_size_t), ('code', P)]
class DSLB(C.Structure): _fields_ = [('binding', U32), ('type', C.c_int), ('count', U32), ('stages', U32), ('imm', P)]
class DSLCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('n', U32), ('b', C.POINTER(DSLB))]
class PLCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('ns', U32), ('ps', C.POINTER(P)), ('npc', U32), ('ppc', P)]
class PSSCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('stage', U32), ('module', P), ('name', C.c_char_p), ('spec', P)]
class CPCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('stage', PSSCI), ('layout', P), ('base', P), ('bi', C.c_int32)]
class BCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('size', U64), ('usage', U32), ('share', C.c_int), ('nq', U32), ('pq', P)]
class MemReq(C.Structure): _fields_ = [('size', U64), ('align', U64), ('bits', U32)]
class MemType(C.Structure): _fields_ = [('flags', U32), ('heap', U32)]
class MemHeap(C.Structure): _fields_ = [('size', U64), ('flags', U32)]
class MemProps(C.Structure): _fields_ = [('ntypes', U32), ('types', MemType * 32), ('nheaps', U32), ('heaps', MemHeap * 16)]
class MAI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('size', U64), ('type', U32)]
class DPS(C.Structure): _fields_ = [('type', C.c_int), ('count', U32)]
class DPCI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('maxSets', U32), ('n', U32), ('ps', C.POINTER(DPS))]
class DSAI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('pool', P), ('n', U32), ('layouts', C.POINTER(P))]
class DBI(C.Structure): _fields_ = [('buffer', P), ('offset', U64), ('range', U64)]
class WDS(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('set', P), ('binding', U32), ('elem', U32), ('count', U32), ('type', C.c_int), ('img', P), ('buf', C.POINTER(DBI)), ('tex', P)]
class CPCI2(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('qfi', U32)]
class CBAI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('pool', P), ('level', C.c_int), ('n', U32)]
class CBBI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('flags', U32), ('inh', P)]
class SubI(C.Structure): _fields_ = [('sType', C.c_int), ('pNext', P), ('nw', U32), ('pw', P), ('pst', P), ('ncb', U32), ('pcb', C.POINTER(P)), ('ns', U32), ('ps', P)]

def ok(r, what):
    if r != 0: raise SystemExit('%s failed: %d' % (what, r))

def run(spv, bufs, groups):
    app = AppInfo(0, None, b'preview', 0, b'preview', 0, (1 << 22) | (1 << 12))
    inst = P(); ok(vk.vkCreateInstance(C.byref(ICI(1, None, 0, C.pointer(app), 0, None, 0, None)), None, C.byref(inst)), 'instance')
    n = U32(1); pd = P(); vk.vkEnumeratePhysicalDevices(inst, C.byref(n), C.byref(pd))
    prio = C.c_float(1.0); q = DQCI(2, None, 0, 0, 1, C.pointer(prio))
    dev = P(); ok(vk.vkCreateDevice(pd, C.byref(DCI(3, None, 0, 1, C.pointer(q), 0, None, 0, None, None)), None, C.byref(dev)), 'device')
    mp = MemProps(); vk.vkGetPhysicalDeviceMemoryProperties(pd, C.byref(mp))
    handles = []
    for data in bufs:
        b = P(); ok(vk.vkCreateBuffer(dev, C.byref(BCI(12, None, 0, len(data), 0x20, 0, 0, None)), None, C.byref(b)), 'buffer')
        mr = MemReq(); vk.vkGetBufferMemoryRequirements(dev, b, C.byref(mr))
        ti = next(i for i in range(mp.ntypes) if (mr.bits >> i) & 1 and (mp.types[i].flags & 6) == 6)
        m = P(); ok(vk.vkAllocateMemory(dev, C.byref(MAI(5, None, mr.size, ti)), None, C.byref(m)), 'memory')
        ok(vk.vkBindBufferMemory(dev, b, m, U64(0)), 'bind')
        ptr = P(); ok(vk.vkMapMemory(dev, m, U64(0), U64(len(data)), 0, C.byref(ptr)), 'map')
        C.memmove(ptr, bytes(data), len(data)); handles.append((b, ptr, len(data)))
    code = C.create_string_buffer(spv, len(spv))
    mod = P(); ok(vk.vkCreateShaderModule(dev, C.byref(SMCI(16, None, 0, len(spv), C.cast(code, P))), None, C.byref(mod)), 'module')
    binds = (DSLB * len(bufs))(*[DSLB(i, 7, 1, 0x20, None) for i in range(len(bufs))])
    dsl = P(); ok(vk.vkCreateDescriptorSetLayout(dev, C.byref(DSLCI(32, None, 0, len(bufs), binds)), None, C.byref(dsl)), 'dsl')
    pl = P(); ok(vk.vkCreatePipelineLayout(dev, C.byref(PLCI(30, None, 0, 1, C.pointer(dsl), 0, None)), None, C.byref(pl)), 'layout')
    pipe = P(); stage = PSSCI(18, None, 0, 0x20, mod, b'main', None)
    ok(vk.vkCreateComputePipelines(dev, None, 1, C.byref(CPCI(29, None, 0, stage, pl, None, -1)), None, C.byref(pipe)), 'pipeline')
    ps = DPS(7, len(bufs)); pool = P(); ok(vk.vkCreateDescriptorPool(dev, C.byref(DPCI(33, None, 0, 1, 1, C.pointer(ps))), None, C.byref(pool)), 'pool')
    ds = P(); ok(vk.vkAllocateDescriptorSets(dev, C.byref(DSAI(34, None, pool, 1, C.pointer(dsl))), C.byref(ds)), 'set')
    infos = [DBI(h[0], 0, h[2]) for h in handles]
    writes = (WDS * len(bufs))(*[WDS(35, None, ds, i, 0, 1, 7, None, C.pointer(infos[i]), None) for i in range(len(bufs))])
    vk.vkUpdateDescriptorSets(dev, len(bufs), writes, 0, None)
    cp = P(); ok(vk.vkCreateCommandPool(dev, C.byref(CPCI2(39, None, 0, 0)), None, C.byref(cp)), 'cmdpool')
    cb = P(); ok(vk.vkAllocateCommandBuffers(dev, C.byref(CBAI(40, None, cp, 0, 1)), C.byref(cb)), 'cmdbuf')
    ok(vk.vkBeginCommandBuffer(cb, C.byref(CBBI(42, None, 1, None))), 'begin')
    vk.vkCmdBindPipeline(cb, 1, pipe)
    vk.vkCmdBindDescriptorSets(cb, 1, pl, 0, 1, C.byref(ds), 0, None)
    vk.vkCmdDispatch(cb, groups[0], groups[1], 1)
    ok(vk.vkEndCommandBuffer(cb), 'end')
    queue = P(); vk.vkGetDeviceQueue(dev, 0, 0, C.byref(queue))
    ok(vk.vkQueueSubmit(queue, 1, C.byref(SubI(4, None, 0, None, None, 1, C.pointer(cb), 0, None)), None), 'submit')
    ok(vk.vkQueueWaitIdle(queue), 'wait')
    b, ptr, size = handles[0]
    return C.string_at(ptr, size)

def main():
    spv = open(sys.argv[1], 'rb').read()
    font = bytes(int(x) for x in re.findall(r'\d+', open(sys.argv[2]).read().split('{', 1)[1]))
    assert len(font) == 98304, len(font)
    bg = background(sys.argv[3])
    ui = ui_buffer(font, sys.argv[4])
    out = run(spv, [bg, ui], ((BOXW + 7) // 8, (BOXH + 7) // 8))
    png_write(sys.argv[5], BOXW, BOXH, out)
    print('written', sys.argv[5])

main()
