"""Windows processes, registry and connections (ctypes; imported on Windows only).

What /proc and systemd answer on Linux. Only processes this user can query are seen, which is what
everything here is about: Steam, SteamVR, its games and FrameWork itself."""
import ctypes
import os
import signal
import time
import winreg
from ctypes import wintypes
from pathlib import Path

kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
user32 = ctypes.WinDLL('user32', use_last_error=True)
ntdll = ctypes.WinDLL('ntdll')
shell32 = ctypes.WinDLL('shell32', use_last_error=True)
INVALID_HANDLE = ctypes.c_void_p(-1).value
QUERY_LIMITED, SYNCHRONIZE = 0x1000, 0x100000
WAIT_TIMEOUT = 0x102
WM_CLOSE = 0x0010


class ProcessEntry(ctypes.Structure):
    _fields_ = [('dwSize', wintypes.DWORD), ('cntUsage', wintypes.DWORD), ('th32ProcessID', wintypes.DWORD),
                ('th32DefaultHeapID', ctypes.c_size_t), ('th32ModuleID', wintypes.DWORD),
                ('cntThreads', wintypes.DWORD), ('th32ParentProcessID', wintypes.DWORD),
                ('pcPriClassBase', wintypes.LONG), ('dwFlags', wintypes.DWORD), ('szExeFile', wintypes.WCHAR * 260)]


class UnicodeString(ctypes.Structure):
    _fields_ = [('Length', wintypes.USHORT), ('MaximumLength', wintypes.USHORT), ('Buffer', ctypes.c_void_p)]


kernel32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
kernel32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
kernel32.Process32FirstW.argtypes = kernel32.Process32NextW.argtypes = [wintypes.HANDLE, ctypes.POINTER(ProcessEntry)]
kernel32.OpenProcess.restype = wintypes.HANDLE
kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
kernel32.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR,
                                                ctypes.POINTER(wintypes.DWORD)]
kernel32.LocalFree.argtypes = [ctypes.c_void_p]
ntdll.NtQueryInformationProcess.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.ULONG,
                                            ctypes.POINTER(wintypes.ULONG)]
shell32.CommandLineToArgvW.restype = ctypes.POINTER(wintypes.LPWSTR)
shell32.CommandLineToArgvW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_int)]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]


def processes():
    """[(pid, program name)] of every process."""
    snapshot = kernel32.CreateToolhelp32Snapshot(2, 0)
    if snapshot in (None, INVALID_HANDLE):
        return []
    found, entry = [], ProcessEntry()
    entry.dwSize = ctypes.sizeof(ProcessEntry)
    try:
        more = kernel32.Process32FirstW(snapshot, ctypes.byref(entry))
        while more:
            found.append((entry.th32ProcessID, entry.szExeFile))
            more = kernel32.Process32NextW(snapshot, ctypes.byref(entry))
    finally:
        kernel32.CloseHandle(snapshot)
    return found


def _with(pid, access, use, default):
    handle = kernel32.OpenProcess(access, False, pid)
    if not handle:
        return default
    try:
        return use(handle)
    finally:
        kernel32.CloseHandle(handle)


def alive(pid):
    return _with(pid, SYNCHRONIZE, lambda handle: kernel32.WaitForSingleObject(handle, 0) == WAIT_TIMEOUT, False)


def image(pid):
    """The program's full path, or ''."""
    def read(handle):
        size = wintypes.DWORD(32768)
        buffer = ctypes.create_unicode_buffer(size.value)
        return buffer.value if kernel32.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(size)) else ''
    return _with(pid, QUERY_LIMITED, read, '')


def command(pid):
    """The process's arguments, its program first; [] when they cannot be read."""
    def read(handle):
        size = wintypes.ULONG(0)
        ntdll.NtQueryInformationProcess(handle, 60, None, 0, ctypes.byref(size))  # ProcessCommandLineInformation
        if not 0 < size.value <= 1 << 20:
            return []
        buffer = ctypes.create_string_buffer(size.value)
        if ntdll.NtQueryInformationProcess(handle, 60, buffer, size, ctypes.byref(size)):
            return []
        text = UnicodeString.from_buffer(buffer)
        line = ctypes.wstring_at(text.Buffer, text.Length // 2) if text.Buffer and text.Length else ''
        if not line:
            return []
        count = ctypes.c_int(0)
        argv = shell32.CommandLineToArgvW(line, ctypes.byref(count))
        if not argv:
            return []
        try:
            return [argv[n] for n in range(count.value)]
        finally:
            kernel32.LocalFree(argv)
    return _with(pid, QUERY_LIMITED, read, [])


def close_windows(pids):
    """Asks the processes' windows to close, as their own close buttons would."""
    pids = set(pids)

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(window, _):
        pid = wintypes.DWORD(0)
        user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
        if pid.value in pids:
            user32.PostMessageW(window, WM_CLOSE, 0, 0)
        return True
    user32.EnumWindows(each, 0)


def python_running(script):
    """This user's Python processes (other than this one) that run `script`."""
    return [pid for pid, name in processes()
            if name.lower() in ('python.exe', 'pythonw.exe') and pid != os.getpid() and
            any(Path(part).name.lower() == script.lower() for part in command(pid)[1:])]


def _end(pids, wait=5.0):
    """Ends the processes and waits until they have gone (a restarted service needs their port)."""
    for pid in pids:
        try:
            os.kill(pid, signal.SIGTERM)  # TerminateProcess
        except OSError:
            pass
    deadline = time.monotonic() + wait
    while any(alive(pid) for pid in pids) and time.monotonic() < deadline:
        time.sleep(0.05)


def stop_python(script):
    """Ends this user's Python processes that run `script` (FrameWork's own services)."""
    _end(python_running(script))


def stop_under(folder):
    """Ends this user's processes whose program is inside `folder` (an install being removed)."""
    root = os.path.normcase(str(Path(folder).resolve())) + os.sep
    _end([pid for pid, _name in processes() if pid != os.getpid() and
          os.path.normcase(image(pid)).startswith(root)])


RUN_KEY = r'Software\Microsoft\Windows\CurrentVersion\Run'


def run_entry(name):
    """A program started at sign-in (HKCU Run), or None."""
    value = registry(RUN_KEY, name)
    return value if isinstance(value, str) else None


def set_run_entry(name, command_line):
    """Starts `command_line` at sign-in; None removes the entry."""
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as handle:
        if command_line is None:
            try:
                winreg.DeleteValue(handle, name)
            except FileNotFoundError:
                pass
        else:
            winreg.SetValueEx(handle, name, 0, winreg.REG_SZ, command_line)


def set_app_id(app_id):
    """Groups this process's windows under the Start menu shortcut's taskbar icon."""
    shell32.SetCurrentProcessExplicitAppUserModelID.argtypes = [wintypes.LPCWSTR]
    shell32.SetCurrentProcessExplicitAppUserModelID(app_id)


def registry(key, name, root=winreg.HKEY_CURRENT_USER):
    """A registry value, or None."""
    try:
        with winreg.OpenKey(root, key) as handle:
            return winreg.QueryValueEx(handle, name)[0]
    except OSError:
        return None


def registry_keys(key, root=winreg.HKEY_CURRENT_USER):
    try:
        with winreg.OpenKey(root, key) as handle:
            return [winreg.EnumKey(handle, n) for n in range(winreg.QueryInfoKey(handle)[0])]
    except OSError:
        return []


def documents():
    value = registry(r'Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders', 'Personal')
    return os.path.expandvars(value) if isinstance(value, str) and value else None


def established_ports(family):
    """Local ports with an established TCP connection; family 2 is IPv4, 23 IPv6."""
    iphlpapi = ctypes.WinDLL('iphlpapi')
    size = wintypes.DWORD(0)
    iphlpapi.GetExtendedTcpTable(None, ctypes.byref(size), False, family, 4, 0)  # TCP_TABLE_OWNER_PID_CONNECTIONS
    size.value += 4096
    buffer = ctypes.create_string_buffer(size.value)
    if iphlpapi.GetExtendedTcpTable(buffer, ctypes.byref(size), False, family, 4, 0):
        return set()
    row, local_port, state = (24, 8, 0) if family == 2 else (56, 20, 48)
    raw, ports = buffer.raw, set()
    for n in range(int.from_bytes(raw[:4], 'little')):
        at = 4 + n * row
        if int.from_bytes(raw[at + state:at + state + 4], 'little') == 5:  # established
            ports.add(int.from_bytes(raw[at + local_port:at + local_port + 2], 'big'))
    return ports
