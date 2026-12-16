"""Start a program on a Windows desktop of its own: its windows are real and shown, but
never on the player's screen. Windows only."""
import ctypes
import ctypes.wintypes as wt
import msvcrt
import os
import struct
import subprocess

k32, u32 = ctypes.WinDLL("kernel32", use_last_error=True), ctypes.WinDLL("user32", use_last_error=True)
u32.CreateDesktopW.restype = wt.HANDLE
u32.CreateDesktopW.argtypes = [wt.LPCWSTR, wt.LPCWSTR, ctypes.c_void_p, wt.DWORD, wt.DWORD, ctypes.c_void_p]
u32.SetThreadDesktop.argtypes = [wt.HANDLE]
k32.WaitForSingleObject.argtypes = [wt.HANDLE, wt.DWORD]
k32.TerminateProcess.argtypes = [wt.HANDLE, wt.UINT]
k32.GetExitCodeProcess.argtypes = [wt.HANDLE, ctypes.c_void_p]

DESKTOP = "bouncer-test"


class Startup(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("r", wt.LPWSTR), ("desktop", wt.LPWSTR), ("title", wt.LPWSTR)] + \
               [(n, wt.DWORD) for n in ("x", "y", "cx", "cy", "cxc", "cyc", "fill", "flags")] + \
               [("show", wt.WORD), ("r2n", wt.WORD), ("r2", ctypes.c_void_p), ("i", wt.HANDLE), ("o", wt.HANDLE), ("e", wt.HANDLE)]


class ProcInfo(ctypes.Structure):
    _fields_ = [("process", wt.HANDLE), ("thread", wt.HANDLE), ("pid", wt.DWORD), ("tid", wt.DWORD)]


def open_desktop():
    desk = u32.CreateDesktopW(DESKTOP, None, None, 0, 0x10000000, None)
    if not desk:
        raise ctypes.WinError(ctypes.get_last_error())
    return desk


def move_thread_there():
    """After this the calling thread can find the windows and post messages to them."""
    if not u32.SetThreadDesktop(open_desktop()):
        raise ctypes.WinError(ctypes.get_last_error())


class Process:
    """The part of subprocess.Popen that the tests need."""

    def __init__(self, args, cwd, env, stdout=None):
        self.desk = open_desktop()
        block = "".join("%s=%s\0" % kv for kv in sorted(env.items(), key=lambda kv: kv[0].upper())) + "\0"
        si, pi = Startup(desktop=DESKTOP), ProcInfo()
        si.cb = ctypes.sizeof(si)
        if stdout:
            si.o = si.e = msvcrt.get_osfhandle(stdout.fileno())
            os.set_handle_inheritable(si.o, True)
            si.flags = 0x100                                    # STARTF_USESTDHANDLES
        flags = 0x400 | 0x08000000                              # Unicode environment, no console window
        if not k32.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline(map(str, args))), None, None,
                                  bool(stdout), flags, ctypes.create_unicode_buffer(block), str(cwd),
                                  ctypes.byref(si), ctypes.byref(pi)):
            raise ctypes.WinError(ctypes.get_last_error())
        self.handle, self.pid = pi.process, pi.pid

    def poll(self):
        if k32.WaitForSingleObject(self.handle, 0):
            return None
        code = wt.DWORD()
        k32.GetExitCodeProcess(self.handle, ctypes.byref(code))
        return code.value

    def wait(self, timeout):
        if k32.WaitForSingleObject(self.handle, int(timeout * 1000)):
            raise subprocess.TimeoutExpired(str(self.pid), timeout)
        return self.poll()

    def kill(self):
        k32.TerminateProcess(self.handle, 1)
        k32.WaitForSingleObject(self.handle, 5000)


# --- windows on that desktop ---

g32 = ctypes.WinDLL("gdi32")
u32.PostMessageW.argtypes = [wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM]
u32.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.c_void_p]
u32.MapVirtualKeyW.argtypes = [wt.UINT, wt.UINT]
u32.GetClientRect.argtypes = [wt.HWND, ctypes.c_void_p]
u32.GetDC.restype, u32.GetDC.argtypes = wt.HDC, [wt.HWND]
u32.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
u32.PrintWindow.argtypes = [wt.HWND, wt.HDC, wt.UINT]
g32.CreateCompatibleDC.restype, g32.CreateCompatibleDC.argtypes = wt.HDC, [wt.HDC]
g32.CreateCompatibleBitmap.restype, g32.CreateCompatibleBitmap.argtypes = wt.HBITMAP, [wt.HDC, ctypes.c_int, ctypes.c_int]
g32.SelectObject.restype, g32.SelectObject.argtypes = wt.HANDLE, [wt.HDC, wt.HANDLE]
g32.GetDIBits.argtypes = [wt.HDC, wt.HBITMAP, wt.UINT, wt.UINT, ctypes.c_void_p, ctypes.c_void_p, wt.UINT]
g32.DeleteObject.argtypes = g32.DeleteDC.argtypes = [wt.HANDLE]


def find_window(pid):
    """The visible window of a process that has a size. The calling thread must be on the desktop (move_thread_there)."""
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def each(hwnd, _):
        owner = wt.DWORD()
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and u32.IsWindowVisible(hwnd) and all(client_size(hwnd)):
            found.append(hwnd)
        return True

    u32.EnumWindows(each, 0)
    return found[0] if found else None


def key(hwnd, vk, down, extended=False):
    """A key as Windows sends it to the window."""
    lparam = 1 | u32.MapVirtualKeyW(vk, 0) << 16 | (1 << 24 if extended else 0) | (0 if down else 0xC0000000)
    u32.PostMessageW(hwnd, 0x100 if down else 0x101, vk, ctypes.c_long(lparam & 0xFFFFFFFF).value)


def mouse(hwnd, button, down, x=0, y=0):
    """Button 0 left, 1 right, 2 middle, or None for a move, as Windows sends it to the window."""
    message, held = (0x200, 0) if button is None else (((0x201, 1), (0x204, 2), (0x207, 16))[button])
    u32.PostMessageW(hwnd, message + (0 if button is None or down else 1), held if down else 0, y << 16 | x)


def client_size(hwnd):
    r = wt.RECT()
    u32.GetClientRect(hwnd, ctypes.byref(r))
    return r.right, r.bottom


def picture(hwnd):
    """What the window shows, as (width, height, BGRX bytes)."""
    w, h = client_size(hwnd)
    dc = u32.GetDC(hwnd)
    mem = g32.CreateCompatibleDC(dc)
    bmp = g32.CreateCompatibleBitmap(dc, w, h)
    old = g32.SelectObject(mem, bmp)
    u32.PrintWindow(hwnd, mem, 3)                               # client area, with what the GPU drew
    g32.SelectObject(mem, old)
    head = (ctypes.c_char * 40).from_buffer_copy(struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0))
    data = ctypes.create_string_buffer(w * h * 4)
    g32.GetDIBits(mem, bmp, 0, h, data, head, 0)
    g32.DeleteObject(bmp), g32.DeleteDC(mem), u32.ReleaseDC(hwnd, dc)
    return w, h, data.raw
