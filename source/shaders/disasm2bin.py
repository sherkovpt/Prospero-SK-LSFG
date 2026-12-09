"""Extrai o codigo de maquina (hex das linhas ';') da secao disasm do RADV_DEBUG=shaders.
The disassembler folds identical consecutive instructions into "(then repeated N times)" (N more copies of the line
before; ACO pads loop starts with s_nop for the instruction prefetch). Those copies are written out too: without them
every branch across the fold lands N instructions off (the v0.1.5-test2 character fix crash, cf_grow)."""
import sys, re, struct
lines = open(sys.argv[1]).read().split("disasm:", 1)[1].splitlines()
out = bytearray()
last = b""
for l in lines:
    m = re.search(r";\s*([0-9a-f]{8}(?:\s+[0-9a-f]{8})*)\s*$", l)
    if m:
        last = b"".join(struct.pack("<I", int(w, 16)) for w in m.group(1).split())
        out += last
    else:
        r = re.search(r"\(then repeated (\d+) times?\)", l)
        if r:
            if not last: sys.exit("disasm2bin: repeat with no instruction before it")
            out += last * int(r.group(1))
    if "s_endpgm" in l: break
open(sys.argv[2], "wb").write(out)
print(len(out), "bytes")
