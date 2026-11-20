# Read-only analysis of the saved November 17 compositor core. Never runs an inferior.
# Usage: gdb -nx -batch -iex 'set debuginfod enabled off' VRCompositor CORE \
#          -x tools/screens_crash_evidence.gdb
# Offsets and NVIDIA allocator layout are specific to the builds checked below.
set pagination off
python
import hashlib
import json
import struct
from pathlib import Path

expected = 'b3747b541c86f683286f13fcce9ed7761e0258ecef3827c5ce915167226947fe'
binary = Path(gdb.current_progspace().filename)
if hashlib.sha256(binary.read_bytes()).hexdigest() != expected:
    raise gdb.GdbError('Unsupported compositor build; offsets must be reviewed first')
if 'libnvidia-glcore.so.620.70.06' not in gdb.execute('info sharedlibrary', to_string=True):
    raise gdb.GdbError('Unsupported driver; allocator layout must be reviewed first')

inferior = gdb.selected_inferior()
def u64(address):
    return struct.unpack('<Q', inferior.read_memory(address, 8))[0]
def u32(address):
    return struct.unpack('<I', inferior.read_memory(address, 4))[0]

frame = gdb.newest_frame().older()
if frame is None:
    raise gdb.GdbError('Missing compositor caller frame')
base = frame.pc() - 0x439bf4
# These runtime function pointers independently identify the call sites.
allocate = u64(base + 0x5102a0)
update = u64(base + 0x50fe70)
if 'vkAllocateDescriptorSets' not in gdb.execute('info symbol ' + hex(allocate), to_string=True):
    raise gdb.GdbError('Unexpected allocation call site')
if 'vkUpdateDescriptorSets' not in gdb.execute('info symbol ' + hex(update), to_string=True):
    raise gdb.GdbError('Unexpected update call site')

stack = int(frame.read_register('rbp'))
# VkDescriptorSetAllocateInfo at rbp-0x460; its output at rbp-0x5c8.
if u32(stack - 0x460) != 34:
    raise gdb.GdbError('Unexpected descriptor allocation structure')
pool = u64(stack - 0x460 + 16)
allocator = pool - 0x50 + 0x158
capacity, words = u32(allocator + 8), u32(allocator + 12)
bitmap = u64(allocator + 24)
if capacity != 200 or words != 7 or u32(allocator + 40) != 0x378:
    raise gdb.GdbError('Unexpected NVIDIA descriptor slot allocator')
bits = [u32(bitmap + i * 4) for i in range(words)]
occupied = sum((bits[i // 32] >> (i % 32)) & 1 for i in range(capacity))
start, end = u64(stack - 0x580), u64(stack - 0x578)
if not 0 < end - start <= 4096 or (end - start) % 64:
    raise gdb.GdbError('Unexpected descriptor write array')
count = (end - start) // 64
sets = [u64(start + i * 64 + 16) for i in range(count)]
print(json.dumps({
    'compositor_sha256': expected,
    'crashing_thread': gdb.selected_thread().ptid[1],
    'descriptor_capacity': capacity,
    'occupied_slots': occupied,
    'bitmap': [hex(value) for value in bits],
    'allocation_output': hex(u64(stack - 0x5c8)),
    'descriptor_write_count': count,
    'destination_sets': [hex(value) for value in sets],
    'allocate_symbol': gdb.execute('info symbol ' + hex(allocate), to_string=True).strip(),
    'update_symbol': gdb.execute('info symbol ' + hex(update), to_string=True).strip(),
}, indent=2))
end
