"""Hard memory limit for long searches: one worker once took 219 GB and brought the machine down.

limit() puts the current process into a Windows job. Children inherit it, a process over its limit gets a
MemoryError or dies, and when the first process ends, whatever it left running ends with it.

uv run tools/guard.py   self-check
"""

import ctypes
import subprocess
import sys
from ctypes import wintypes

GB = 1 << 30
PROCESS_MEMORY, JOB_MEMORY, KILL_ON_CLOSE = 0x100, 0x200, 0x2000
_job = None  # stays open until this process ends


class Limits(ctypes.Structure):
    _fields_ = [
        ("process_time", ctypes.c_int64), ("job_time", ctypes.c_int64), ("flags", wintypes.DWORD),
        ("min_set", ctypes.c_size_t), ("max_set", ctypes.c_size_t), ("processes", wintypes.DWORD),
        ("affinity", ctypes.c_size_t), ("priority", wintypes.DWORD), ("scheduling", wintypes.DWORD),
        ("io", ctypes.c_uint64 * 6), ("process_memory", ctypes.c_size_t), ("job_memory", ctypes.c_size_t),
        ("peak_process", ctypes.c_size_t), ("peak_job", ctypes.c_size_t),
    ]


def limit(process_gb=1.5, total_gb=16):
    global _job
    if _job:
        return
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.restype = kernel.GetCurrentProcess.restype = wintypes.HANDLE
    kernel.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
    kernel.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    kernel.SetPriorityClass.argtypes = [wintypes.HANDLE, wintypes.DWORD]
    kernel.SetPriorityClass(kernel.GetCurrentProcess(), 0x40)  # idle: whoever uses the machine comes first; children inherit it
    info = Limits(flags=PROCESS_MEMORY | JOB_MEMORY | KILL_ON_CLOSE,
                  process_memory=int(process_gb * GB), job_memory=int(total_gb * GB))
    _job = kernel.CreateJobObjectW(None, None)
    if not (_job and kernel.SetInformationJobObject(_job, 9, ctypes.byref(info), ctypes.sizeof(info))
            and kernel.AssignProcessToJobObject(_job, kernel.GetCurrentProcess())):
        raise ctypes.WinError(ctypes.get_last_error())


if __name__ == "__main__":
    limit(0.5, 1)
    big = [sys.executable, "-c", "x = bytearray(700 << 20)"]
    small = [sys.executable, "-c", "x = bytearray(100 << 20)"]
    assert subprocess.run(small).returncode == 0
    assert b"MemoryError" in subprocess.run(big, capture_output=True).stderr  # the child is limited as well
    try:
        bytearray(700 << 20)
    except MemoryError:
        print("ok")
    else:
        raise SystemExit("no limit")
