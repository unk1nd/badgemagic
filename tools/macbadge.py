"""The badge over USB on macOS, which has no /dev/hidraw: through the system's own IOKit, nothing to install.
Used by fxscene.py and fwupdate.py for "--send usb"."""
import collections
import ctypes as c
import sys
import time

VID, PID = 0x0416, 0x5020  # fw/src/usb/dev.c
REPORT_CB = c.CFUNCTYPE(None, c.c_void_p, c.c_int32, c.c_void_p, c.c_int, c.c_uint32, c.POINTER(c.c_uint8), c.c_long)


def check_name(name):
    """--send wants "usb" on macOS and a hidraw device elsewhere; true on macOS"""
    mac = sys.platform == "darwin"
    if mac != (name == "usb"):
        sys.exit("on macOS use --send usb" if mac else "--send usb is for macOS; here use --send /dev/hidrawN")
    return mac


def _load():
    path = "/System/Library/Frameworks/%s.framework/%s"
    cf = c.CDLL(path % ("CoreFoundation", "CoreFoundation"))
    io = c.CDLL(path % ("IOKit", "IOKit"))
    ptr, num, u32, i32 = c.c_void_p, c.c_long, c.c_uint32, c.c_int32
    for lib, name, res, *args in (
            (cf, "CFStringCreateWithCString", ptr, ptr, c.c_char_p, u32),
            (cf, "CFNumberCreate", ptr, ptr, num, ptr),
            (cf, "CFNumberGetValue", c.c_ubyte, ptr, num, ptr),
            (cf, "CFDictionaryCreate", ptr, ptr, ptr, ptr, num, ptr, ptr),
            (cf, "CFSetGetCount", num, ptr),
            (cf, "CFSetGetValues", None, ptr, ptr),
            (cf, "CFRetain", ptr, ptr),
            (cf, "CFRelease", None, ptr),
            (cf, "CFRunLoopGetCurrent", ptr),
            (cf, "CFRunLoopRunInMode", i32, ptr, c.c_double, c.c_ubyte),
            (io, "IOHIDManagerCreate", ptr, ptr, u32),
            (io, "IOHIDManagerSetDeviceMatching", None, ptr, ptr),
            (io, "IOHIDManagerCopyDevices", ptr, ptr),
            (io, "IOHIDDeviceGetProperty", ptr, ptr, ptr),
            (io, "IOHIDDeviceOpen", i32, ptr, u32),
            (io, "IOHIDDeviceClose", i32, ptr, u32),
            (io, "IOHIDDeviceSetReport", i32, ptr, c.c_int, num, c.c_char_p, num),
            (io, "IOHIDDeviceRegisterInputReportCallback", None, ptr, ptr, num, REPORT_CB, ptr),
            (io, "IOHIDDeviceScheduleWithRunLoop", None, ptr, ptr, ptr),
            (io, "IOHIDDeviceUnscheduleFromRunLoop", None, ptr, ptr, ptr)):
        f = getattr(lib, name)
        f.restype, f.argtypes = res, args
    return cf, io


if sys.platform == "darwin":
    cf, io = _load()


def _text(s):
    return cf.CFStringCreateWithCString(None, s, 0x08000100)  # UTF-8


def _devices():
    """the badges on USB now, each to be given back with CFRelease"""
    keys = (c.c_void_p * 2)(_text(b"VendorID"), _text(b"ProductID"))
    vals = (c.c_void_p * 2)(*(cf.CFNumberCreate(None, 3, c.byref(c.c_int32(v))) for v in (VID, PID)))  # 3: SInt32
    want = cf.CFDictionaryCreate(None, keys, vals, 2, c.addressof(c.c_char.in_dll(cf, "kCFTypeDictionaryKeyCallBacks")),
                                 c.addressof(c.c_char.in_dll(cf, "kCFTypeDictionaryValueCallBacks")))
    manager = io.IOHIDManagerCreate(None, 0)
    io.IOHIDManagerSetDeviceMatching(manager, want)
    found = io.IOHIDManagerCopyDevices(manager)
    devs = []
    if found:
        arr = (c.c_void_p * cf.CFSetGetCount(found))()
        cf.CFSetGetValues(found, arr)
        devs = [cf.CFRetain(d) for d in arr]
        cf.CFRelease(found)
    for o in (manager, want, *keys, *vals):
        cf.CFRelease(o)
    return devs


def release():
    """the release number (bcdDevice) of the badge on USB, or None"""
    devs = _devices()
    res = None
    if devs:
        key, v = _text(b"VersionNumber"), c.c_int32()
        n = io.IOHIDDeviceGetProperty(devs[0], key)
        if n and cf.CFNumberGetValue(n, 3, c.byref(v)):
            res = v.value
        cf.CFRelease(key)
    for d in devs:
        cf.CFRelease(d)
    return res


class MacBadge:
    def __init__(self):
        devs = _devices()
        if len(devs) != 1:
            sys.exit(f"{len(devs)} badges on USB: leave only one plugged in" if devs else
                     "no badge on USB: is it plugged in and switched on?")
        self.dev = devs[0]
        self._check(io.IOHIDDeviceOpen(self.dev, 0), "open")
        self.answers = collections.deque()
        self.buf = (c.c_uint8 * 64)()  # the buffer and the callback must live as long as the device is open
        self.cb = REPORT_CB(lambda ctx, res, dev, kind, rid, data, n: self.answers.append(bytes(data[:n])))
        self.loop, self.mode = cf.CFRunLoopGetCurrent(), c.c_void_p.in_dll(cf, "kCFRunLoopDefaultMode")
        io.IOHIDDeviceRegisterInputReportCallback(self.dev, self.buf, 64, self.cb, None)
        io.IOHIDDeviceScheduleWithRunLoop(self.dev, self.loop, self.mode)

    @staticmethod
    def _check(err, what):
        if err:
            raise OSError(f"badge: {what} failed (IOKit error 0x{err & 0xffffffff:08x})")

    def write(self, data):
        """like a write to hidraw: the first byte is the report number, which IOKit takes separately"""
        self._check(io.IOHIDDeviceSetReport(self.dev, 1, data[0], data[1:], len(data) - 1), "write")  # 1: output

    def read(self, timeout):
        """the next report from the badge, or None after timeout seconds"""
        end = time.monotonic() + timeout
        while not self.answers:
            left = end - time.monotonic()
            cf.CFRunLoopRunInMode(self.mode, max(0, left), 1)
            if left <= 0:
                break
        return self.answers.popleft() if self.answers else None

    def close(self):
        if self.dev:
            io.IOHIDDeviceUnscheduleFromRunLoop(self.dev, self.loop, self.mode)
            io.IOHIDDeviceClose(self.dev, 0)
            cf.CFRelease(self.dev)
            self.dev = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
