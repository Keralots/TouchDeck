"""TouchDeck companion configuration normalization and metric identity."""

import copy
import os
import re
import shutil
import socket
import time
import uuid

from constants import MAX_METRICS


APP_VERSION = "1.8.0"  # shown to the user, the same as the firmware release
CONFIG_VERSION = "4.1"  # format of the saved configuration
MAX_METRIC_ID = 32  # MAX_METRICS in the firmware: the deck rejects higher ids
MAX_STREAM_LABEL = 15
MAX_PC_NAME = 23  # the firmware keeps 24 bytes
MAX_PANELS = 4


def clean_device_address(value):
    """Normalize an IPv4 address or hostname with an optional HTTP port."""
    if not isinstance(value, str):
        raise ValueError("Enter an IP address or hostname with an optional HTTP port.")
    parts = value.strip().lower().split(":")
    host = parts[0].removesuffix(".")
    if (len(parts) > 2 or len(host) > 253 or not host
            or any(not re.fullmatch(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?", label)
                   for label in host.split("."))):
        raise ValueError("Enter an IP address or hostname with an optional HTTP port.")
    if len(parts) == 2:
        if not re.fullmatch(r"[0-9]{1,5}", parts[1]) or not 1 <= int(parts[1]) <= 65535:
            raise ValueError("HTTP port must be between 1 and 65535.")
        return "%s:%d" % (host, int(parts[1]))
    return host


def device_host(address):
    return clean_device_address(address).split(":", 1)[0]


def clean_deck_pin(value):
    """The device's portal PIN: 4 to 8 digits, else empty."""
    pin = str(value or "").strip()
    return pin if re.fullmatch(r"[0-9]{4,8}", pin) else ""


def clean_pair_key(value):
    key = str(value or "")
    return key if len(key) == 64 and all(c in "0123456789abcdef" for c in key) else ""


def quarantine_unreadable_config(path, err):
    """Copy a config that will not parse to a dated sidecar. Returns its path.

    Without this the next save silently overwrites the damaged file and the
    user's whole setup is gone with no copy anywhere.
    """
    dst = "%s.corrupt-%s.json" % (os.path.splitext(path)[0], time.strftime("%Y%m%d-%H%M%S"))
    try:
        shutil.copy2(path, dst)
    except Exception:
        dst = ""
    print("")
    print("!" * 60)
    print("  CONFIGURATION COULD NOT BE READ")
    print("!" * 60)
    print("  %s" % path)
    print("  %s" % err)
    if dst:
        print("  A copy was kept as:")
        print("    %s" % dst)
        print("  Starting with defaults. Your old settings are in that copy.")
    else:
        print("  The file could NOT be copied aside - do not save until you")
        print("  have backed it up yourself, or the settings will be lost.")
    print("!" * 60)
    print("")
    return dst


def clean_pc_name(value):
    """A printable PC name for the device's PC list and metric tiles."""
    text = "" if value is None else str(value)
    return "".join(ch for ch in text if 32 <= ord(ch) <= 126).strip()[:MAX_PC_NAME]


def sensor_key(sensor):
    """Return the persistent identity used across rescans and selection changes."""
    return (sensor.get("wmi_identifier") or
            "%s_%s" % (sensor.get("source", ""), sensor.get("display_name", "")))


def clean_stream_label(value):
    """Keep labels safe for the firmware's fixed 16-byte metric-name buffer."""
    text = "" if value is None else str(value)
    return "".join(ch for ch in text if 32 <= ord(ch) <= 126)[:MAX_STREAM_LABEL]


def _valid_metric_id(value):
    try:
        metric_id = int(value)
    except (TypeError, ValueError):
        return None
    return metric_id if 1 <= metric_id <= MAX_METRIC_ID else None


def _next_metric_id(used):
    for metric_id in range(1, MAX_METRIC_ID + 1):
        if metric_id not in used:
            return metric_id
    raise ValueError("No free metric IDs remain.")


def normalize_config(config):
    """Migrate a copied SmallOLED/v4 config into the TouchDeck schema.

    Existing valid metric IDs win so installed layouts keep their bindings.
    A persistent sensor-key map then remembers IDs while sensors are deselected,
    reordered, or temporarily missing during discovery.
    """
    out = copy.deepcopy(config or {})
    out["version"] = CONFIG_VERSION
    out.setdefault("esp32_ip", "")
    out["serial_port"] = str(out.get("serial_port") or "auto").strip()[:64] or "auto"
    out.setdefault("udp_port", 4210)
    out.setdefault("update_interval", 3)
    out["audio_viz"] = bool(out.get("audio_viz", False))  # stream audio to visualizer tiles
    out.setdefault("metrics", [])
    # Identifies this PC to the device (several PCs can feed one TouchDeck).
    pc_id = str(out.get("pc_id") or "")
    if not (len(pc_id) == 12 and all(c in "0123456789abcdef" for c in pc_id)):
        out["pc_id"] = uuid.uuid4().hex[:12]
    out["pc_name"] = clean_pc_name(out.get("pc_name")) or clean_pc_name(socket.gethostname()) or "PC"
    # Control from the device: the key comes from pairing, the port is ours.
    out["pc_key"] = clean_pair_key(out.get("pc_key"))
    out["deck_pin"] = clean_deck_pin(out.get("deck_pin"))
    panels = []
    seen = set()
    for panel in out.get("panels", []) if isinstance(out.get("panels"), list) else []:
        if not isinstance(panel, dict):
            continue
        try:
            address = clean_device_address(panel.get("address"))
        except ValueError:
            continue
        identity = address.removesuffix(":80")
        if identity in seen:
            continue
        seen.add(identity)
        panels.append({"address": address, "key": clean_pair_key(panel.get("key"))})
        if len(panels) == MAX_PANELS:
            break
    out["panels"] = panels
    try:
        port = int(out.get("cmd_port") or 4211)
    except (TypeError, ValueError):
        port = 4211
    out["cmd_port"] = port if 1024 <= port <= 65535 else 4211

    old_map = out.get("metric_ids")
    if not isinstance(old_map, dict):
        old_map = {}

    metrics = [m for m in out.get("metrics", []) if isinstance(m, dict)][:MAX_METRICS]
    # Ids a new number should avoid: selected sensors first, then remembered ones.
    selected_ids = {_valid_metric_id(metric.get("id")) for metric in metrics}
    known_ids = selected_ids | {_valid_metric_id(value) for value in old_map.values()}
    used = set()
    id_map = {}

    for metric in metrics:
        key = sensor_key(metric)
        metric_id = _valid_metric_id(metric.get("id"))
        if metric_id in used:
            metric_id = None
        if metric_id is None:
            mapped = _valid_metric_id(old_map.get(key))
            metric_id = mapped if mapped not in used | selected_ids else None
        if metric_id is None:
            try:
                metric_id = _next_metric_id(used | known_ids)
            except ValueError:
                metric_id = _next_metric_id(used | selected_ids)
        used.add(metric_id)
        metric["id"] = metric_id
        metric["custom_label"] = clean_stream_label(metric.get("custom_label", ""))
        if key:
            id_map[key] = metric_id

    # Keep remembered IDs for deselected sensors, provided they do not conflict
    # with currently selected metrics or an earlier remembered identity.
    remembered_used = set(used)
    for key, value in old_map.items():
        key = str(key)
        if not key or key in id_map:
            continue
        metric_id = _valid_metric_id(value)
        if metric_id is None or metric_id in remembered_used:
            continue
        id_map[key] = metric_id
        remembered_used.add(metric_id)

    out["metrics"] = metrics
    out["metric_ids"] = id_map
    # OLED layout state is deliberately not part of the color companion. The
    # TouchDeck device portal owns screen slots, aliases, styles, and theme.
    out.pop("layout", None)
    return out


def metric_id_for(config, key, keep=()):
    """Return or allocate the persistent ID for a sensor identity.

    With every ID taken, a remembered sensor outside `keep` gives up its own.
    """
    id_map = config.setdefault("metric_ids", {})
    existing = _valid_metric_id(id_map.get(key))
    if existing is not None:
        return existing
    used = {_valid_metric_id(value) for value in id_map.values()}
    used.discard(None)
    if len(used) >= MAX_METRIC_ID:
        spare = next((k for k in id_map if k != key and k not in keep), None)
        if spare is not None:
            used.discard(_valid_metric_id(id_map.pop(spare)))
    metric_id = _next_metric_id(used)
    id_map[key] = metric_id
    return metric_id
