# Offline only: analyze a saved SteamVR 2.19.3 transfer-ring abort; never run an inferior.
set pagination off
python
import hashlib,json,struct
from pathlib import Path
binary=Path(gdb.current_progspace().filename)
allowed={'b3747b541c86f683286f13fcce9ed7761e0258ecef3827c5ce915167226947fe','e16e01eefa44ed709a00aaf1617538f595def0d1805d9674349c9c380dd1e813'}
digest=hashlib.sha256(binary.read_bytes()).hexdigest()
if digest not in allowed:raise gdb.GdbError('Unsupported compositor build')
inferior=gdb.selected_inferior();frame=gdb.newest_frame();result=None
while frame:
    try:
        base=frame.pc()-0x42fca2
        if bytes(inferior.read_memory(base+0x42fb1b,6))==bytes.fromhex('483dffffff0f'):
            renderer=int(frame.read_register('rbx'));cursor=struct.unpack('<Q',inferior.read_memory(renderer+0x460,8))[0];request=int(frame.read_register('r12'))
            if not 0<=cursor<256*1024*1024 or not 0<request<=256*1024*1024:raise gdb.GdbError('Unexpected transfer allocator layout')
            result={'compositor_sha256':digest,'thread':gdb.selected_thread().ptid[1],'ring_capacity':256*1024*1024,'cursor':cursor,'upload_bytes':request,'remaining_before_end':256*1024*1024-cursor,'overflow_bytes':cursor+request-256*1024*1024}
            break
    except gdb.MemoryError:pass
    frame=frame.older()
if result is None:raise gdb.GdbError('Saved stack does not match the checked transfer overflow call site')
print(json.dumps(result,sort_keys=True))
end
