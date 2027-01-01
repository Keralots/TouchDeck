"""v4 lifecycle: one persistent process.

pywebview owns the main thread (required on Windows); the HTTP server, the UDP
monitor loop, the system-tray icon and the single-instance listener all run on
background threads. Closing the window hides it to the tray; tray "Quit" is the
real exit. Worker threads never poke the window directly - they go through the
gui_* chokepoint (the EdgeChromium backend marshals show/hide/destroy onto the
GUI thread internally).
"""

import socket
import threading
import time
import webbrowser

from app_state import AppState
from config_model import device_host, normalize_config
import pc_control
import pc_state
from art_server import ART
import serial_link
import audio_spectrum
import udp_stream
import server as srv

try:
    import webview
    WEBVIEW_AVAILABLE = True
except Exception:
    webview = None
    WEBVIEW_AVAILABLE = False

_window = None
_window_shown = False
_quitting = False
_stop = threading.Event()
_httpd = None
_core = None
_state = None
_serial_link = None
_tray = None


# ---------------------------------------------------------------------------
# GUI chokepoint - the only place window methods are called
# ---------------------------------------------------------------------------
def gui_show():
    global _window_shown
    if _window is None:
        return
    try:
        _window.show()
        _window_shown = True
        try:
            _window.restore()  # un-minimize if needed
        except Exception:
            pass
    except Exception as e:
        print("window show failed: %s" % e)


def gui_hide():
    global _window_shown
    if _window is None:
        return
    try:
        _window.hide()
        _window_shown = False
    except Exception as e:
        print("window hide failed: %s" % e)


def gui_quit():
    global _quitting
    _quitting = True
    _stop.set()
    pc_state.STATE.stop()
    ART.stop()
    audio_spectrum.stop_all()
    if _serial_link is not None:
        _serial_link.stop()
    if _httpd is not None:
        try:
            _httpd.shutdown()
        except Exception:
            pass
    if _window is not None:
        try:
            _window.destroy()
        except Exception:
            pass


# ---------------------------------------------------------------------------
# JS bridge: native save/open dialogs (a Blob <a download> is a no-op inside the
# embedded WebView2, so Export/Import in the window go through here; the browser
# fallback in portal.js handles plain-browser mode).
# ---------------------------------------------------------------------------
_FILE_TYPES = ('JSON files (*.json)', 'All files (*.*)')


class _JsApi:
    def window_shown(self):
        # WebView2 keeps document.hidden false for a window hidden to the tray.
        return _window_shown

    def save_text(self, text, name):
        try:
            res = _window.create_file_dialog(
                webview.SAVE_DIALOG, save_filename=(name or "config.json"), file_types=_FILE_TYPES)
            if not res:
                return {"ok": False, "cancelled": True}
            path = res if isinstance(res, str) else res[0]
            with open(path, "w", encoding="utf-8") as f:
                f.write(text or "")
            return {"ok": True, "path": path}
        except Exception as e:
            return {"ok": False, "error": str(e)}

    def open_text(self):
        try:
            res = _window.create_file_dialog(
                webview.OPEN_DIALOG, allow_multiple=False, file_types=_FILE_TYPES)
            if not res:
                return {"ok": False, "cancelled": True}
            path = res[0] if isinstance(res, (list, tuple)) else res
            with open(path, "r", encoding="utf-8") as f:
                return {"ok": True, "text": f.read(), "path": path}
        except Exception as e:
            return {"ok": False, "error": str(e)}

    def pick_folder(self):
        try:
            res = _window.create_file_dialog(webview.FOLDER_DIALOG)
            if not res:
                return {"ok": False, "cancelled": True}
            return {"ok": True, "path": res[0] if isinstance(res, (list, tuple)) else res}
        except Exception as e:
            return {"ok": False, "error": str(e)}

    def open_url(self, url):
        try:
            if not str(url).startswith(("http://", "https://")):
                raise ValueError("Only web links can be opened.")
            return {"ok": bool(webbrowser.open(str(url)))}
        except Exception as e:
            return {"ok": False, "error": str(e)}


# ---------------------------------------------------------------------------
# Sensor source detection (for the monitor) - REST first, then WMI
# ---------------------------------------------------------------------------
def _detect_source():
    # Platform-specific: the core probes its sensor source and sets the status
    # text (Windows: REST/WMI; Linux: psutil/lm-sensors availability).
    try:
        _core.detect_source(_state)
    except Exception as e:
        print("source detection failed: %s" % e)


# ---------------------------------------------------------------------------
# UDP monitor loop (reads the live config from AppState each tick)
# ---------------------------------------------------------------------------
def _packet_identity(cfg):
    return udp_stream.packet_identity(cfg)


_lan = {"ip": "", "until": 0.0}


def _lan_ip(cfg):
    """This PC's LAN address, so a deck fed over USB can still fetch covers over WiFi."""
    now = time.monotonic()
    if now >= _lan["until"]:
        ip = ""
        # Connecting a UDP socket sends nothing; it only picks the outgoing interface.
        for target in (cfg.get("esp32_ip"), "192.0.2.1"):
            if not target:
                continue
            try:
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
                    probe.connect((device_host(target), 9))
                    ip = probe.getsockname()[0]
                break
            except (OSError, ValueError):
                pass
        _lan.update(ip=ip, until=now + 30)
    return _lan["ip"]


def _send_packet(sock, cfg, payload):
    usb_connected = _serial_link is not None and _serial_link.is_connected()
    if usb_connected and "art_port" in payload and _lan_ip(cfg):
        payload["ip"] = _lan_ip(cfg)
    payload, data = pc_state.encode_packet(payload)
    try:
        if usb_connected:
            _serial_link.send(payload)
    finally:
        udp_stream.send_packet(sock, cfg, data, include_deck=not usb_connected)


def _wait_for_metrics(sock, deadline, next_state_send):
    while not _stop.wait(0):
        now = time.monotonic()
        if now >= deadline:
            break
        if pc_state.STATE.changed.is_set() and now >= next_state_send:
            pc_state.STATE.changed.clear()
            cfg = _state.get_config()
            payload = _packet_identity(cfg)
            payload["pcstate"] = pc_state.STATE.read()
            try:
                _send_packet(sock, cfg, payload)
            except Exception as e:
                print("state send error: %s" % e)
            next_state_send = time.monotonic() + 0.25
        delay = min(0.05, max(0, deadline - time.monotonic()))
        if pc_state.STATE.changed.is_set():
            _stop.wait(min(delay, max(0, next_state_send - time.monotonic())))
        else:
            pc_state.STATE.changed.wait(delay)
    return next_state_send


def _monitor_loop():
    core = _core
    if core.PYTHONCOM_AVAILABLE:
        try:
            core.pythoncom.CoInitialize()
        except Exception:
            pass
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        core.psutil.cpu_percent(interval=1)
    except Exception:
        pass
    last_good = {}
    gen = _state.generation()
    last_lhm_check = 0.0
    last_reach_check = 0.0
    next_state_send = 0.0

    while not _stop.is_set():
        cfg = _state.get_config()
        g = _state.generation()
        if g != gen:
            gen = g
            last_good = {}
        metrics = cfg.get("metrics") or []
        usb_connected = _serial_link is not None and _serial_link.is_connected()
        if not metrics or (not cfg.get("esp32_ip") and not usb_connected and not cfg.get("panels")):
            _state.set_monitoring(False)
            if cfg.get("esp32_ip") or usb_connected or cfg.get("panels"):
                next_state_send = _wait_for_metrics(sock, time.monotonic() + 1.0, next_state_send)
            else:
                _stop.wait(1.0)
            continue
        _state.set_monitoring(True)
        now = time.time()

        status = core.STATUS_OK
        if core.use_rest_api and not core.lhm_health_monitor.is_healthy:
            status = core.STATUS_API_ERROR if core.is_lhm_process_running() else core.STATUS_LHM_NOT_RUNNING
            if now - last_lhm_check >= 5:
                last_lhm_check = now
                if core.is_lhm_process_running():
                    ok, _c, _e = core.check_rest_api_connectivity(core.rest_api_host, core.rest_api_port)
                    if ok:
                        core.lhm_health_monitor.record_success()
                        status = core.STATUS_OK

        snapshot = None
        try:
            snapshot = core.build_snapshot(cfg)
            payload, values, _fresh, last_good, _stale = core.collect_metrics(cfg, snapshot, last_good, status)
            payload.update(_packet_identity(cfg))
            pc_state.STATE.changed.clear()
            state = pc_state.STATE.read()
            if state:
                payload["pcstate"] = state
            _send_packet(sock, cfg, payload)
            _state.update_values(values)
        except Exception as e:
            print("send error: %s" % e)

        try:
            core.recover_source(_state, cfg, snapshot)
        except Exception as e:
            print("source recovery error: %s" % e)

        # Light reachability probe for the status readout (every ~10s).
        if usb_connected:
            _state.set_reachable(True)
        elif cfg.get("esp32_ip") and now - last_reach_check >= 10:
            last_reach_check = now
            try:
                with socket.create_connection((cfg["esp32_ip"], 80), timeout=0.5):
                    _state.set_reachable(True)
            except OSError:
                _state.set_reachable(False)

        # Pace on a deadline, not a fixed sleep: sleeping the full interval after
        # the work made the real period `work + interval` (a 1s setting sent every
        # ~2.5s once the sensor sweep is counted). Subtract the elapsed work so the
        # period is the interval, falling back to a small floor when a cycle
        # overruns so a slow sensor source can't spin us into a tight send loop.
        interval = max(0.2, float(cfg.get("update_interval", 3)))
        deadline = time.monotonic() + max(0.05, interval - (time.time() - now))
        next_state_send = _wait_for_metrics(sock, deadline, next_state_send)

    try:
        sock.close()
    except Exception:
        pass
    if core.PYTHONCOM_AVAILABLE:
        try:
            core.pythoncom.CoUninitialize()
        except Exception:
            pass


# ---------------------------------------------------------------------------
# Tray + single-instance show watcher
# ---------------------------------------------------------------------------
def _make_tray():
    core = _core
    if not core.TRAY_AVAILABLE:
        return None
    img = core.create_tray_icon()

    def on_configure(icon, item):
        gui_show()

    def on_quit(icon, item):
        try:
            icon.stop()
        except Exception:
            pass
        gui_quit()

    extra = getattr(core, "tray_items", list)()
    return core.pystray.Icon(
        "touchdeck_companion", img, "TouchDeck Companion",
        menu=core.pystray.Menu(
            core.pystray.MenuItem("Configure", on_configure, default=True),
            *extra,
            core.pystray.MenuItem("Quit", on_quit),
        ),
    )


def _start_background(tray_icon, notify_startup):
    """Runs once the GUI loop is live (passed to webview.start)."""
    # Show requests from a second launch (single-instance IPC).
    def show_watcher():
        ev = getattr(_core, "_show_event", None)
        while not _stop.is_set():
            if ev is not None and ev.wait(0.5):
                ev.clear()
                gui_show()
            elif ev is None:
                _stop.wait(0.5)
    threading.Thread(target=show_watcher, daemon=True, name="show-watcher").start()

    if tray_icon is not None:
        def run_tray():
            try:
                tray_icon.run(setup=lambda i: _tray_ready(i, notify_startup))
            except Exception as e:
                print("tray failed: %s" % e)
        threading.Thread(target=run_tray, daemon=True, name="tray").start()


def _tray_notify(title, text):
    print("%s: %s" % (title, text))
    try:
        _tray.notify(text, title)
    except Exception as e:
        print("tray notice failed: %s" % e)


def _tray_refresh():
    try:
        _tray.update_menu()
    except Exception as e:
        print("tray menu update failed: %s" % e)


def _tray_ready(icon, notify_startup):
    try:
        icon.visible = True
        if notify_startup:
            icon.notify("Monitoring your PC in the background. Right-click to configure or quit.",
                        "TouchDeck Companion is running")
    except Exception:
        pass


# ---------------------------------------------------------------------------
# Entry point (called from core.main on the primary launch)
# ---------------------------------------------------------------------------
def run(core, start_hidden=False, notify_startup=False):
    global _core, _state, _httpd, _window, _window_shown, _serial_link, _tray
    _core = core

    loaded = core.load_config() or dict(core.DEFAULT_CONFIG)
    config = normalize_config(loaded)
    if config != loaded:
        core.save_config(config)
    _state = AppState(config)
    ART.start()
    pc_state.STATE.start()

    _httpd, port = srv.make_server(core, _state)
    srv.serve(_httpd)
    url = "http://127.0.0.1:%d/" % port
    print("Config UI at %s" % url)

    threading.Thread(target=_detect_source, daemon=True, name="detect-source").start()
    threading.Thread(target=pc_control.listen, args=(_state, _stop), daemon=True,
                     name="pc-control").start()
    _serial_link = serial_link.SerialLink(_state, _stop)
    _serial_link.start()
    audio_spectrum.ensure(_state.get_config())  # visualizer tiles, if enabled
    threading.Thread(target=_monitor_loop, daemon=True, name="monitor").start()
    threading.Thread(target=srv.watch_pairing, args=(core, _state, _stop), daemon=True,
                     name="pair-watch").start()

    if not WEBVIEW_AVAILABLE:
        # No native window backend: serve and open the browser instead.
        print("pywebview not available - open the UI in your browser.")
        try:
            webbrowser.open(url)
        except Exception:
            pass
        try:
            while not _stop.wait(1.0):
                pass
        except KeyboardInterrupt:
            gui_quit()
        return

    tray_icon = _tray = _make_tray()
    if tray_icon is not None and hasattr(core, "start_sensor_watch"):
        core.start_sensor_watch(_state, _stop, _tray_notify, _tray_refresh)
    _window_shown = not start_hidden
    _window = webview.create_window(
        "TouchDeck Companion", url,
        width=1180, height=820, min_size=(900, 600), hidden=start_hidden,
        js_api=_JsApi())

    def on_closing():
        # Hide to tray instead of quitting, unless a real Quit is in progress.
        if _quitting:
            return True
        gui_hide()
        return False
    _window.events.closing += on_closing

    webview.start(lambda: _start_background(tray_icon, notify_startup))
    # webview.start returns when the window is destroyed (tray Quit).
    _stop.set()
    pc_state.STATE.stop()
    ART.stop()
    audio_spectrum.stop_all()
    _serial_link.stop()
