"""Notices when LibreHardwareMonitor crashes, says so and starts it again."""

import ctypes
import os
import threading
import time
from ctypes import wintypes

import psutil

POLL_S = 5
START_WAIT_S = 30        # a started LHM shows up as a process within this time
MISSING_NOTICE_S = 60    # LHM not there this long after our own start
RESTART_LIMIT = 3        # automatic restarts per RESTART_WINDOW_S
RESTART_WINDOW_S = 3600

NAME = "LibreHardwareMonitor"
_NO_READINGS = "Temperatures, fans and GPU readings are not available."
_FROM_TRAY = "Right-click the TouchDeck tray icon to start it."

_SYNCHRONIZE = 0x00100000
_QUERY_LIMITED = 0x1000

_kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
_kernel32.OpenProcess.restype = wintypes.HANDLE
_kernel32.OpenProcess.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.DWORD)
_kernel32.WaitForSingleObject.argtypes = (wintypes.HANDLE, wintypes.DWORD)
_kernel32.GetExitCodeProcess.argtypes = (wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD))
_kernel32.CloseHandle.argtypes = (wintypes.HANDLE,)


class LhmProcess:
    """A running LHM. Its open handle keeps the exit code readable afterwards."""

    def __init__(self, pid, path):
        self.pid = pid
        self.path = path
        self._handle = _kernel32.OpenProcess(_SYNCHRONIZE | _QUERY_LIMITED, False, pid)

    def running(self):
        if not self._handle:
            return psutil.pid_exists(self.pid)
        return _kernel32.WaitForSingleObject(self._handle, 0) != 0

    def exit_code(self):
        """The exit code of an ended process, None when Windows does not tell."""
        code = wintypes.DWORD()
        if not self._handle or not _kernel32.GetExitCodeProcess(self._handle, ctypes.byref(code)):
            return None
        return code.value

    def close(self):
        if self._handle:
            _kernel32.CloseHandle(self._handle)
            self._handle = None


def find_lhm():
    for proc in psutil.process_iter(["name"]):
        if NAME.lower() not in (proc.info["name"] or "").lower().replace(" ", ""):
            continue
        try:
            return LhmProcess(proc.pid, proc.exe())
        except psutil.NoSuchProcess:
            continue
        except psutil.Error:
            return LhmProcess(proc.pid, "")
    return None


def _same_file(a, b):
    clean = lambda p: os.path.normcase(os.path.normpath(os.path.expandvars(p.strip().strip('"'))))
    return bool(a and b) and clean(a) == clean(b)


def run_task_for(path):
    """Run the user's own scheduled task that starts this exe. False when there is none.

    Such a task can start LHM as administrator without a UAC prompt."""
    import pythoncom
    import win32com.client
    pythoncom.CoInitialize()
    try:
        service = win32com.client.Dispatch("Schedule.Service")
        service.Connect()
        folders = [service.GetFolder("\\")]
        while folders:
            folder = folders.pop()
            folders += [f for f in folder.GetFolders(0) if f.Path.lower() != "\\microsoft"]
            for task in folder.GetTasks(1):  # hidden ones too
                definition = task.Definition
                if not task.Enabled or not definition.Settings.AllowDemandStart:
                    continue
                if any(a.Type == 0 and _same_file(a.Path, path) for a in definition.Actions):
                    task.Run("")
                    return True
        return False
    except Exception as e:
        print("LHM task lookup failed: %s" % e)
        return False
    finally:
        pythoncom.CoUninitialize()


def launch(path):
    """Start LHM the way a double-click does; Windows asks for administrator rights."""
    try:
        os.startfile(path, "open", "", os.path.dirname(path))
    except OSError as e:
        print("LHM not started: %s" % e)


class LhmWatch:
    def __init__(self, find=find_lhm, run_task=run_task_for, launch=launch):
        self._find, self._run_task, self._launch = find, run_task, launch
        self.notify = lambda title, text: None
        self.on_change = lambda: None   # can_start() may have changed
        self._proc = None
        self._path = ""
        self._since = None              # first check without LHM ever seen
        self._noticed_missing = False
        self._restarts = []
        self._waiting_until = None      # an automatic restart is under way

    def can_start(self):
        return bool(self._path) and self._proc is None

    def start_now(self):
        """Tray menu. On a thread: the UAC prompt blocks the caller."""
        if self.can_start():
            threading.Thread(target=self._launch, args=(self._path,), daemon=True,
                             name="lhm-start").start()

    def step(self, needed, has_readings, now):
        """One check. needed: an LHM sensor is selected; has_readings: values arrive."""
        ended = None
        if self._proc is not None:
            if self._proc.running():
                return
            ended, self._proc = self._proc, None
        code = ended.exit_code() if ended else None
        if ended:
            ended.close()
            print("LHM ended, exit code %s" % ("unknown" if code is None else hex(code)))

        self._proc = self._find()
        if self._proc is not None:
            self._path = self._proc.path or self._path
            if self._waiting_until is not None:
                self._waiting_until = None
                self.notify(NAME + " restarted", "It had crashed. Sensor readings are back in a moment.")
            self.on_change()
            return
        if ended:
            self.on_change()
            if needed and code != 0:  # 0 = closed by the user
                self._crashed(now)
        elif self._waiting_until is not None:
            if now >= self._waiting_until:
                self._waiting_until = None
                self._say_down("It crashed and did not start again.")
        elif not self._path:
            self._check_missing(needed, has_readings, now)

    def _crashed(self, now):
        self._restarts = [t for t in self._restarts if now - t < RESTART_WINDOW_S]
        if len(self._restarts) >= RESTART_LIMIT:
            self._say_down("It keeps crashing.")
        elif self._path and self._run_task(self._path):
            self._restarts.append(now)
            self._waiting_until = now + START_WAIT_S
        else:
            self._say_down("It crashed or was ended.")

    def _check_missing(self, needed, has_readings, now):
        if not needed or has_readings:
            self._since = None
            return
        if self._since is None:
            self._since = now
        if now - self._since >= MISSING_NOTICE_S and not self._noticed_missing:
            self._noticed_missing = True
            self._say_down("Start it as administrator.")

    def _say_down(self, why):
        parts = [why, _NO_READINGS] + ([_FROM_TRAY] if self.can_start() else [])
        self.notify(NAME + " is not running", " ".join(parts))

    def run(self, state, stop, has_readings):
        while not stop.is_set():
            try:
                metrics = state.get_config().get("metrics") or []
                needed = any(m.get("source") == "wmi" for m in metrics)
                self.step(needed, has_readings(), time.monotonic())
            except Exception as e:
                print("LHM watch error: %s" % e)
            stop.wait(POLL_S)
