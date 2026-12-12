"""Minimal Windows HID access via ctypes. No third-party dependencies.

Only what N/RGB needs: enumerate HID interfaces, open by VID/PID +
usage page, write output reports, read input reports with timeout, and
get/set feature reports.
"""
import ctypes
from ctypes import wintypes

setupapi = ctypes.WinDLL("setupapi", use_last_error=True)
hid = ctypes.WinDLL("hid", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)


class GUID(ctypes.Structure):
    _fields_ = [("Data1", wintypes.DWORD), ("Data2", wintypes.WORD),
                ("Data3", wintypes.WORD), ("Data4", ctypes.c_ubyte * 8)]


HID_GUID = GUID(0x4D1E55B2, 0xF16F, 0x11CF,
                (ctypes.c_ubyte * 8)(0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30))


class SP_DEVICE_INTERFACE_DATA(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.DWORD), ("InterfaceClassGuid", GUID),
                ("Flags", wintypes.DWORD), ("Reserved", ctypes.POINTER(ctypes.c_ulong))]


class SP_DEVICE_INTERFACE_DETAIL_DATA_W(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.DWORD), ("DevicePath", wintypes.WCHAR * 512)]


class HIDD_ATTRIBUTES(ctypes.Structure):
    _fields_ = [("Size", wintypes.ULONG), ("VendorID", wintypes.USHORT),
                ("ProductID", wintypes.USHORT), ("VersionNumber", wintypes.USHORT)]


class HIDP_CAPS(ctypes.Structure):
    _fields_ = [("Usage", wintypes.USHORT), ("UsagePage", wintypes.USHORT),
                ("InputReportByteLength", wintypes.USHORT),
                ("OutputReportByteLength", wintypes.USHORT),
                ("FeatureReportByteLength", wintypes.USHORT),
                ("Reserved", wintypes.USHORT * 17),
                ("NumberLinkCollectionNodes", wintypes.USHORT),
                ("NumberInputButtonCaps", wintypes.USHORT),
                ("NumberInputValueCaps", wintypes.USHORT),
                ("NumberInputDataIndices", wintypes.USHORT),
                ("NumberOutputButtonCaps", wintypes.USHORT),
                ("NumberOutputValueCaps", wintypes.USHORT),
                ("NumberOutputDataIndices", wintypes.USHORT),
                ("NumberFeatureButtonCaps", wintypes.USHORT),
                ("NumberFeatureValueCaps", wintypes.USHORT),
                ("NumberFeatureDataIndices", wintypes.USHORT)]


class OVERLAPPED(ctypes.Structure):
    _fields_ = [("Internal", ctypes.POINTER(ctypes.c_ulong)),
                ("InternalHigh", ctypes.POINTER(ctypes.c_ulong)),
                ("Offset", wintypes.DWORD), ("OffsetHigh", wintypes.DWORD),
                ("hEvent", wintypes.HANDLE)]


DIGCF_PRESENT = 0x02
DIGCF_DEVICEINTERFACE = 0x10
GENERIC_READ = 0x80000000
GENERIC_WRITE = 0x40000000
FILE_SHARE_READ = 0x01
FILE_SHARE_WRITE = 0x02
OPEN_EXISTING = 3
FILE_FLAG_OVERLAPPED = 0x40000000
INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value
WAIT_OBJECT_0 = 0
ERROR_IO_PENDING = 997

setupapi.SetupDiGetClassDevsW.restype = wintypes.HANDLE
setupapi.SetupDiGetClassDevsW.argtypes = [ctypes.POINTER(GUID), wintypes.LPCWSTR,
                                          wintypes.HWND, wintypes.DWORD]
setupapi.SetupDiEnumDeviceInterfaces.restype = wintypes.BOOL
setupapi.SetupDiEnumDeviceInterfaces.argtypes = [wintypes.HANDLE, ctypes.c_void_p,
                                                 ctypes.POINTER(GUID), wintypes.DWORD,
                                                 ctypes.c_void_p]
setupapi.SetupDiGetDeviceInterfaceDetailW.restype = wintypes.BOOL
setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [wintypes.HANDLE, ctypes.c_void_p,
                                                      ctypes.c_void_p, wintypes.DWORD,
                                                      ctypes.POINTER(wintypes.DWORD),
                                                      ctypes.c_void_p]
setupapi.SetupDiDestroyDeviceInfoList.restype = wintypes.BOOL
setupapi.SetupDiDestroyDeviceInfoList.argtypes = [wintypes.HANDLE]
kernel32.CreateFileW.restype = wintypes.HANDLE
kernel32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                 ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD,
                                 wintypes.HANDLE]
kernel32.CreateEventW.restype = wintypes.HANDLE
kernel32.CreateEventW.argtypes = [ctypes.c_void_p, wintypes.BOOL, wintypes.BOOL, wintypes.LPCWSTR]
kernel32.WaitForSingleObject.restype = wintypes.DWORD
kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
kernel32.GetOverlappedResult.restype = wintypes.BOOL
kernel32.GetOverlappedResult.argtypes = [wintypes.HANDLE, ctypes.c_void_p,
                                         ctypes.POINTER(wintypes.DWORD), wintypes.BOOL]
kernel32.ReadFile.restype = wintypes.BOOL
kernel32.ReadFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
                              ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
kernel32.WriteFile.restype = wintypes.BOOL
kernel32.WriteFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
                               ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
kernel32.CloseHandle.restype = wintypes.BOOL
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
kernel32.CancelIo.restype = wintypes.BOOL
kernel32.CancelIo.argtypes = [wintypes.HANDLE]
hid.HidD_GetAttributes.restype = wintypes.BOOL
hid.HidD_GetAttributes.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
hid.HidD_GetPreparsedData.restype = wintypes.BOOL
hid.HidD_GetPreparsedData.argtypes = [wintypes.HANDLE, ctypes.POINTER(ctypes.c_void_p)]
hid.HidD_FreePreparsedData.restype = wintypes.BOOL
hid.HidD_FreePreparsedData.argtypes = [ctypes.c_void_p]
hid.HidP_GetCaps.restype = ctypes.c_long
hid.HidP_GetCaps.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
hid.HidD_SetFeature.restype = wintypes.BOOL
hid.HidD_SetFeature.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.ULONG]
hid.HidD_GetFeature.restype = wintypes.BOOL
hid.HidD_GetFeature.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.ULONG]


def _device_paths():
    devs = setupapi.SetupDiGetClassDevsW(ctypes.byref(HID_GUID), None, None,
                                         DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)
    if devs == INVALID_HANDLE_VALUE or not devs:
        return []
    paths = []
    try:
        idx = 0
        while True:
            iface = SP_DEVICE_INTERFACE_DATA()
            iface.cbSize = ctypes.sizeof(iface)
            if not setupapi.SetupDiEnumDeviceInterfaces(devs, None, ctypes.byref(HID_GUID),
                                                        idx, ctypes.byref(iface)):
                break
            detail = SP_DEVICE_INTERFACE_DETAIL_DATA_W()
            detail.cbSize = 8 if ctypes.sizeof(ctypes.c_void_p) == 8 else 6
            needed = wintypes.DWORD(0)
            if setupapi.SetupDiGetDeviceInterfaceDetailW(devs, ctypes.byref(iface),
                                                         ctypes.byref(detail),
                                                         ctypes.sizeof(detail),
                                                         ctypes.byref(needed), None):
                paths.append(detail.DevicePath)
            idx += 1
    finally:
        setupapi.SetupDiDestroyDeviceInfoList(devs)
    return paths


class HidDevice:
    def __init__(self, path, vid, pid, usage_page, usage, in_len, out_len, feat_len):
        self.path = path
        self.vid = vid
        self.pid = pid
        self.usage_page = usage_page
        self.usage = usage
        self.in_len = in_len
        self.out_len = out_len
        self.feat_len = feat_len
        self._handle = None

    def __repr__(self):
        return (f"<HID {self.vid:04X}:{self.pid:04X} page={self.usage_page:04X} "
                f"usage={self.usage:04X} in={self.in_len} out={self.out_len} feat={self.feat_len}>")

    def open(self):
        h = kernel32.CreateFileW(self.path, GENERIC_READ | GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, None,
                                 OPEN_EXISTING, FILE_FLAG_OVERLAPPED, None)
        if h == INVALID_HANDLE_VALUE or not h:
            raise OSError(f"CreateFile failed err={ctypes.get_last_error()} path={self.path}")
        self._handle = h
        return self

    def close(self):
        if self._handle:
            kernel32.CloseHandle(self._handle)
            self._handle = None

    def __enter__(self):
        return self.open()

    def __exit__(self, *exc):
        self.close()

    def write(self, data: bytes):
        """Write an output report (first byte = report ID)."""
        buf = ctypes.create_string_buffer(bytes(data), len(data))
        written = wintypes.DWORD(0)
        ov = OVERLAPPED()
        ov.hEvent = kernel32.CreateEventW(None, True, False, None)
        try:
            ok = kernel32.WriteFile(self._handle, buf, len(data), ctypes.byref(written),
                                    ctypes.byref(ov))
            if not ok:
                err = ctypes.get_last_error()
                if err != ERROR_IO_PENDING:
                    raise OSError(f"WriteFile failed err={err}")
                if kernel32.WaitForSingleObject(ov.hEvent, 2000) != WAIT_OBJECT_0:
                    kernel32.CancelIo(self._handle)
                    raise TimeoutError("HID write timed out")
                if not kernel32.GetOverlappedResult(self._handle, ctypes.byref(ov),
                                                    ctypes.byref(written), False):
                    raise OSError(f"GetOverlappedResult(write) err={ctypes.get_last_error()}")
            return written.value
        finally:
            kernel32.CloseHandle(ov.hEvent)

    def read(self, size: int, timeout_ms: int = 1000):
        """Read one input report; returns bytes or None on timeout."""
        buf = ctypes.create_string_buffer(size)
        read_n = wintypes.DWORD(0)
        ov = OVERLAPPED()
        ov.hEvent = kernel32.CreateEventW(None, True, False, None)
        try:
            ok = kernel32.ReadFile(self._handle, buf, size, ctypes.byref(read_n),
                                   ctypes.byref(ov))
            if not ok:
                err = ctypes.get_last_error()
                if err != ERROR_IO_PENDING:
                    raise OSError(f"ReadFile failed err={err}")
                if kernel32.WaitForSingleObject(ov.hEvent, timeout_ms) != WAIT_OBJECT_0:
                    kernel32.CancelIo(self._handle)
                    kernel32.WaitForSingleObject(ov.hEvent, 200)
                    return None
                if not kernel32.GetOverlappedResult(self._handle, ctypes.byref(ov),
                                                    ctypes.byref(read_n), False):
                    raise OSError(f"GetOverlappedResult(read) err={ctypes.get_last_error()}")
            return buf.raw[:read_n.value]
        finally:
            kernel32.CloseHandle(ov.hEvent)

    def set_feature(self, data: bytes):
        buf = ctypes.create_string_buffer(bytes(data), len(data))
        if not hid.HidD_SetFeature(self._handle, buf, len(data)):
            raise OSError(f"HidD_SetFeature failed err={ctypes.get_last_error()}")

    def get_feature(self, report_id: int, size: int) -> bytes:
        buf = ctypes.create_string_buffer(size)
        buf[0] = bytes([report_id])
        if not hid.HidD_GetFeature(self._handle, buf, size):
            raise OSError(f"HidD_GetFeature failed err={ctypes.get_last_error()}")
        return buf.raw


def enumerate_devices(vid=None, pid=None):
    """List HID interfaces, optionally filtered by VID/PID. Does not keep handles open."""
    found = []
    for path in _device_paths():
        h = kernel32.CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None,
                                 OPEN_EXISTING, 0, None)
        if h == INVALID_HANDLE_VALUE or not h:
            continue
        try:
            attrs = HIDD_ATTRIBUTES()
            attrs.Size = ctypes.sizeof(attrs)
            if not hid.HidD_GetAttributes(h, ctypes.byref(attrs)):
                continue
            if vid is not None and attrs.VendorID != vid:
                continue
            if pid is not None and attrs.ProductID != pid:
                continue
            usage_page = usage = in_len = out_len = feat_len = 0
            pp = ctypes.c_void_p()
            if hid.HidD_GetPreparsedData(h, ctypes.byref(pp)):
                caps = HIDP_CAPS()
                if hid.HidP_GetCaps(pp, ctypes.byref(caps)) >= 0:
                    usage_page, usage = caps.UsagePage, caps.Usage
                    in_len = caps.InputReportByteLength
                    out_len = caps.OutputReportByteLength
                    feat_len = caps.FeatureReportByteLength
                hid.HidD_FreePreparsedData(pp)
            found.append(HidDevice(path, attrs.VendorID, attrs.ProductID,
                                   usage_page, usage, in_len, out_len, feat_len))
        finally:
            kernel32.CloseHandle(h)
    return found


def find(vid, pid, usage_page=None, min_out=0, min_feat=0, usage=None):
    """First matching interface, or None."""
    for dev in enumerate_devices(vid, pid):
        if usage_page is not None and dev.usage_page != usage_page:
            continue
        if usage is not None and dev.usage != usage:
            continue
        if dev.out_len < min_out or dev.feat_len < min_feat:
            continue
        return dev
    return None
