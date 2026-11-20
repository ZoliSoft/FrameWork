# SteamVR descriptor-pool exhaustion — November 17

**Follow-up:** the user reproduced the same failure on Dashboard transitions.
Two additional cores confirm a full pool. Screens revision 8 and a reversible
exact-build pool-capacity workaround are now installed; see
[the Dashboard crash update and rollback instructions](MULTI_MONITOR_DASHBOARD_2026-11-17.md).
The investigation and revision 7 receipt below describe the preceding state.

**Follow-up:** the two new Dashboard-transition cores also show a full 200-slot
pool and null descriptor writes. A reversible exact-build capacity workaround
and Screens revision 8 are described in
[the Dashboard update](MULTI_MONITOR_DASHBOARD_2026-11-17.md).

## Finding

Both saved NVIDIA compositor crashes have the same demonstrated cause:
SteamVR's fixed 200-slot descriptor pool is completely occupied,
`vkAllocateDescriptorSets` fails, and the compositor continues with a null
descriptor set. It sends ten descriptor writes targeting that null set to
`vkUpdateDescriptorSets`. NVIDIA's driver then dereferences it and faults at
address `0x108`.

This is invalid Vulkan use by the compositor. The driver frame in the backtrace
is where the invalid call crashes; it does not establish an NVIDIA-specific
allocation or capture defect. Screens adds rendering work that can expose the
limit. Whether the pool fills because of excessive work within a frame, delayed
reclamation or a leak is not established by these two snapshots.

## Direct evidence from this PC

| Saved crash | Compositor / render thread PID | Pool capacity | Occupied slots | Allocation output | Null destination writes |
| --- | --- | --- | --- | --- | --- |
| 10:10:07 | 1717851 / 1717958 | 200 | 200 | `0x0` | 10 of 10 |
| 12:10:33 | 1841809 / 1841926 | 200 | 200 | `0x0` | 10 of 10 |

The slot bitmap in **both** dumps is six `0xffffffff` words followed by
`0x000000ff`: exactly 200 occupied slots. These are the NVIDIA descriptor-set
allocator's occupancy bits, rather than a count inferred from a log message.

The installed compositor's SHA-256 is
`b3747b541c86f683286f13fcce9ed7761e0258ecef3827c5ce915167226947fe`;
ELF build ID `83a578b9b12f7fead2ef11c2e0d3a2a664697d7e`.
The loaded driver is `libnvidia-glcore.so.620.70.06`.

Read-only disassembly of this build establishes the call chain (these are ELF
virtual offsets, not patch-file offsets):

- `0x4375b9`–`0x43766f` creates the fixed pool: 1,600 uniform-buffer descriptors,
  800 samplers, 3,200 sampled images, 3,200 storage images and `maxSets = 200`.
- `0x4398b0` calls the function pointer resolved as `vkAllocateDescriptorSets`.
  The allocation result is tested, and its error branch at `0x43a4c0` logs the
  fatal `UNKNOWN_ERROR` at source line **3719** (`0xe87`).
- That error branch rejoins the normal descriptor-write path at `0x4398c4`.
  The saved allocation output at `rbp-0x5c8` is null in both cores.
- `0x439bf2` calls the function pointer resolved as `vkUpdateDescriptorSets`.
  The saved write vector has ten entries, all with `dstSet = 0`.
- The NVIDIA implementation reads that handle, derives a null internal object,
  and faults on `mov 0x108(%rbx),%r8` with `rbx = 0`, at driver offset `0xd213dd`.

The 12:10 capture also logs 1,184 overlay mip builds over 20 seconds. That is
evidence of substantial changing-overlay work, not a measure of simultaneous
descriptor use or proof that the application leaked anything.

## Reproduce the analysis without starting VR

The original compressed cores remain in `/var/lib/systemd/coredump/`. Exports:

```sh
coredumpctl dump 1841809 --output=/tmp/framework-vrcompositor-1841809.core
gdb -nx -batch -iex 'set debuginfod enabled off' \
  ~/.local/share/Steam/steamapps/common/SteamVR/bin/linux64/vrcompositor \
  /tmp/framework-vrcompositor-1841809.core \
  -x tools/screens_crash_evidence.gdb
```

Repeat with PID 1717851 for the earlier failure. The
[GDB evidence reader](../../tools/screens_crash_evidence.gdb) verifies the compositor
hash, driver version, runtime Vulkan function pointers and allocator shape before
reading the bitmap and null descriptor writes. It never executes the inferior.
It was run successfully against both cores.

Full outputs from this investigation are saved as
`/tmp/framework-screens-descriptor-evidence.txt` and
`/tmp/framework-screens-descriptor-evidence-1010.txt`.

## Upstream corroboration and scope of a fix

[SteamVR-for-Linux issue 1067](https://github.com/ValveSoftware/SteamVR-for-Linux/issues/1067)
reports the same source line and null descriptor update on NVIDIA and AMD. Its
discussion independently identifies the 200-set pool and reports relief from
increasing its capacity. That corroborates the locally observed pool exhaustion;
it does not prove that a larger pool is a complete long-term fix.

A complete compositor fix needs adequate pool capacity/reclamation and an error
path that stops before using an unallocated descriptor set. A narrowly scoped,
reversible capacity workaround could be tested against this exact build; none
was applied during the initial root-cause investigation. The subsequent
[Dashboard update](MULTI_MONITOR_DASHBOARD_2026-11-17.md) records the workaround.

Floor-reflection settings address the separate transfer-ring assertion at line
5777. They cannot repair this pool or its invalid error path. Raw overlay uploads
still need compositor rendering, so switching away from Vulkan submission is not
an established solution to this crash either.

## Revision 7 installation

The tested Screens revision 7 was installed with `pc/install-screens.sh`.
Installed helper and candidate SHA-256 both equal
`72d2d1ece918a22ecc44dc0aed8f0394a59c71d2e01b6efaec3ce7584c3d0c54`.
The PC companion and GUI are active; SteamVR and Screens were stopped at the
post-install check. The helper loads on the next normal SteamVR start.

Revision 7 prevents late helper submissions after Quit. It does **not** alter
SteamVR's pool and should not be presented as the fix for these compositor crashes.
The later helper SIGSEGV at 12:11:47 is a separate follow-on failure while
submitting after the compositor had already died.
