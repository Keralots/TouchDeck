(function () {
  "use strict";
  const $ = (id) => document.getElementById(id),
    qa = (s, r = document) => Array.from(r.querySelectorAll(s));
  let config = null,
    pageVersion = "", // the firmware this page came from
    dirty = false,
    saving = false /* a save in flight: the page stays until it ends */,
    previewBusy = false,
    toastTimer = 0,
    populating = false,
    selectedMetricId = 0,
    dragPayload = null;
  function esc(v) {
    return String(v == null ? "" : v).replace(
      /[&<>"']/g,
      (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c],
    );
  }
  function fmtBytes(n) {
    n = Number(n) || 0;
    return n > 1048576 ? (n / 1048576).toFixed(1) + " MB" : Math.round(n / 1024) + " KB";
  }
  function fmtUptime(s) {
    s = Number(s) || 0;
    const d = Math.floor(s / 86400);
    s %= 86400;
    const h = Math.floor(s / 3600);
    const m = Math.floor((s % 3600) / 60);
    return (d ? d + "d " : "") + h + "h " + m + "m";
  }
  function showToast(message, error) {
    const t = $("toast");
    t.textContent = message;
    t.className = "toast show" + (error ? " error" : "");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => (t.className = "toast"), 4200);
  }
  /* Signed out (PIN changed, session over): show the sign-in page. With unsaved
     changes the browser asks first, and a sign-in in another tab lets them be saved. */
  const plainFetch = window.fetch.bind(window);
  let signedOut = false;
  window.fetch = async (url, options) => {
    const r = await plainFetch(url, options);
    if (r.status === 401 && new URL(r.url).origin === location.origin && !signedOut) {
      signedOut = true;
      location.reload();
    } else if (r.ok) signedOut = false;
    return r;
  };
  async function getJson(url, options) {
    const r = await fetch(url, options);
    let data = {};
    try {
      data = await r.json();
    } catch (e) {}
    if (!r.ok) throw new Error(data.message || data.error || "Request failed: " + r.status);
    return data;
  }

  function applyTheme() {
    const mode = document.documentElement.dataset.mode || "dark",
      accent = document.documentElement.dataset.accent || "green";
    qa("[data-mode-choice]").forEach((b) => b.classList.toggle("on", b.dataset.modeChoice === mode));
    qa("[data-accent-choice]").forEach((b) => b.classList.toggle("on", b.dataset.accentChoice === accent));
    const meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.content = mode === "dark" ? "#161512" : "#f4f0e7";
  }
  qa("[data-mode-choice]").forEach((b) =>
    b.addEventListener("click", () => {
      document.documentElement.dataset.mode = b.dataset.modeChoice;
      localStorage.setItem("sn_mode", b.dataset.modeChoice);
      applyTheme();
    }),
  );
  qa("[data-accent-choice]").forEach((b) =>
    b.addEventListener("click", () => {
      document.documentElement.dataset.accent = b.dataset.accentChoice;
      localStorage.setItem("sn_accent", b.dataset.accentChoice);
      applyTheme();
    }),
  );
  applyTheme();

  function activeForm() {
    const page = document.querySelector(".page.active");
    return page ? page.querySelector(".portal-form") : null;
  }
  /* State a page keeps outside its form, saved by the same bar: window.snPageSave[page] =
     { dirty(), save(), revert() }, set by deck.js for the Printers page. */
  function pageExtra() {
    const page = document.querySelector(".page.active");
    return (page && window.snPageSave && window.snPageSave[page.dataset.page]) || null;
  }
  function updateSaveBar() {
    const f = activeForm();
    $("saveBar").classList.toggle("hidden", !f);
    if (!f) return;
    const x = pageExtra(),
      d = dirty || !!(x && x.dirty());
    $("saveBtnText").textContent = f.dataset.saveLabel || "Save settings";
    $("saveMeta").classList.toggle("clean", !d);
    $("saveMeta").querySelector(".txt").textContent = !d
      ? "All saved"
      : (x && x.dirty() && x.note && x.note()) || "Unsaved changes";
  }
  window.snSaveBarUpdate = updateSaveBar;
  async function showPage(name) {
    const current = document.querySelector(".page.active")?.dataset.page;
    if (current === name) {
      document.documentElement.classList.remove("nav-open");
      $("navToggle").setAttribute("aria-expanded", "false");
      return true;
    }
    if (saving) return false;
    if (dirty) {
      if (!confirm("Discard unsaved changes on this page?")) return false;
      if (!(await loadConfig())) return false;
    }
    if (config && document.querySelector('.nav-item.hidden[data-nav="' + name + '"]')) name = "deck";
    if (name !== "hardware") stopLedPreview();
    if (name === "light" || name === "hardware") loadEntityLists();
    if (name === "hardware") loadAudio();
    agentPolling(name === "agent");
    qa(".page").forEach((p) => p.classList.toggle("active", p.dataset.page === name));
    if (name === "hardware" && encoderStatusVisible()) scheduleStatus(0);
    else if (current === "hardware") scheduleStatus(2000);
    if (name === "pc") refreshMetrics();
    qa(".nav-item").forEach((b) => b.classList.toggle("active", b.dataset.nav === name));
    const button = document.querySelector('.nav-item[data-nav="' + name + '"]');
    $("crumb").textContent = button ? button.textContent.replace(/\s+/g, " ").trim() : "TouchDeck";
    document.documentElement.classList.remove("nav-open");
    $("navToggle").setAttribute("aria-expanded", "false");
    updateSaveBar();
    try {
      localStorage.setItem("sn_page", name);
    } catch (e) {}
    return true;
  }
  qa(".nav-item").forEach((b) =>
    b.addEventListener("click", () => showPage(b.dataset.nav)),
  ); /* cross links inside card text, such as "see the Display page". Nothing listens for the hash, so without this they only changed the URL. */
  document.addEventListener("click", (e) => {
    const a = e.target.closest("a[data-page]");
    if (!a) return;
    e.preventDefault();
    showPage(a.dataset.page);
  });
  $("navToggle").addEventListener("click", () => {
    const open = document.documentElement.classList.toggle("nav-open");
    $("navToggle").setAttribute("aria-expanded", open ? "true" : "false");
  });
  $("navScrim").addEventListener("click", () => showPage(document.querySelector(".nav-item.active").dataset.nav));

  /* formRev counts edits: a save clears dirty only if nothing changed while it was sent. */
  let formRev = 0;
  function markDirty() {
    if (populating) return;
    formRev++;
    dirty = true;
    updateSaveBar();
  }
  qa(".portal-form").forEach((f) => {
    f.addEventListener("input", markDirty);
    f.addEventListener("change", markDirty);
    f.addEventListener("submit", (e) => e.preventDefault());
  });
  window.addEventListener("beforeunload", (e) => {
    if (!dirty) return;
    e.preventDefault();
    e.returnValue = "";
  });
  function setVal(id, value) {
    const e = $(id);
    if (e) e.value = value == null ? "" : value;
  }
  function setCheck(id, value) {
    const e = $(id);
    if (e) e.checked = !!value;
  }
  function updateRangeLabels() {
    const pct = (id) => Math.round((Number($(id).value) * 100) / 255) + "%";
    $("brightnessVal").textContent = pct("brightness");
    $("nightBrightnessVal").textContent = pct("nightBrightness");
    $("nightWakeLevelVal").textContent = pct("nightWakeLevel");
    $("warnThresholdVal").textContent = $("warnThreshold").value === "0" ? "Off" : $("warnThreshold").value + "%";
    $("ledBrightnessVal").textContent = pct("ledBrightness");
    $("ledNightBrightnessVal").textContent = pct("ledNightBrightness");
    $("glassTintVal").textContent = $("glassTint").value + "%";
    $("glassBlurVal").textContent = $("glassBlur").value === "0" ? "Off" : $("glassBlur").value + " px";
    $("glassDimVal").textContent = $("glassDim").value + "%";
    $("glassOnVal").textContent = $("glassOn").value + "%";
    $("glassBendVal").textContent = $("glassBend").value === "0" ? "Off" : $("glassBend").value + " px";
    $("sleepDimVal").textContent = $("sleepDim").value + "%";
    $("sleepNightDimVal").textContent = $("sleepNightDim").value === "0" ? "Off" : $("sleepNightDim").value + "%";
    $("hapticStrengthVal").textContent = $("hapticStrength").value + "%";
    $("hapticMsVal").textContent = $("hapticMs").value + " ms";
    $("audioVolumeVal").textContent = $("audioVolume").value + "%";
    $("agentPgaVal").textContent =
      [0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33, 34.5, 36, 37.5][Number($("agentPga").value)] + " dB";
    $("agentBoostVal").textContent = "+" + $("agentBoost").value + " dB";
  }
  [
    "brightness",
    "nightBrightness",
    "nightWakeLevel",
    "warnThreshold",
    "ledBrightness",
    "ledNightBrightness",
    "glassTint",
    "glassBlur",
    "glassDim",
    "glassOn",
    "glassBend",
    "sleepDim",
    "sleepNightDim",
    "hapticStrength",
    "hapticMs",
    "audioVolume",
    "agentPga",
    "agentBoost",
  ].forEach((id) => $(id).addEventListener("input", updateRangeLabels));
  function updateGlassFields() {
    const g = $("theme").value === "2";
    $("glassLook").classList.toggle("hidden", !g);
  }
  $("theme").addEventListener("change", updateGlassFields);
  // Animations: the presets as touch, on/off, page, card (as on the deck);
  // switching to Custom starts from the preset that was chosen.
  const FX_SETS = [
    [0, 0, 0, 0],
    [1, 1, 1, 1],
    [2, 2, 2, 2],
    [3, 3, 3, 3],
    [4, 4, 4, 1],
  ];
  const FX_IDS = ["fxTouch", "fxToggle", "fxPage", "fxCard"];
  let fxPreset = 0;
  function updateFxFields() {
    const v = Number($("tileFx").value);
    if (v === 5 && !populating) FX_SETS[fxPreset].forEach((x, i) => setVal(FX_IDS[i], x));
    if (v < 5) fxPreset = v;
    $("fxCustom").classList.toggle("hidden", v !== 5);
  }
  $("tileFx").addEventListener("change", updateFxFields);
  function updateGlassEdge() {
    $("glassBendField").classList.toggle("hidden", $("glassEdge").value !== "1");
  }
  $("glassEdge").addEventListener("change", updateGlassEdge);
  for (let h = 0; h < 24; h++) $("dailyHour").add(new Option(String(h).padStart(2, "0") + ":00", h));
  function updateDailyFields() {
    /* Slideshow tiles (deck.js) can need the downloads too. */
    $("dailyFields").classList.toggle("hidden", !["1", "2"].includes($("wallSource").value) && !window.snTilesDaily);
    $("wallFollowField").classList.toggle("hidden", $("wallSource").value !== "3");
  }
  window.snDailySync = updateDailyFields;
  $("wallSource").addEventListener("change", updateDailyFields);
  function updateNightWallFields() {
    const on = $("nightWall").value !== "0";
    $("nightByField").classList.toggle("hidden", !on);
    $("nightHourFields").classList.toggle("hidden", !on || $("nightBy").value !== "1");
  }
  $("nightWall").addEventListener("change", updateNightWallFields);
  function updateFrameClockFields() {
    const off = !$("frameClock").checked;
    ["frameCorner", "frameSize", "frameWeather"].forEach((id) => ($(id).disabled = off));
  }
  $("frameClock").addEventListener("change", updateFrameClockFields);
  $("nightBy").addEventListener("change", updateNightWallFields);
  function updateNightFields() {
    $("nightScheduleFields").classList.toggle("hidden", !$("nightEnabled").checked);
  }
  $("nightEnabled").addEventListener("change", updateNightFields);
  function updateSleepFields() {
    const page = $("sleepMode").value === "page";
    const dim = $("sleepMode").value === "dim" || (page && $("sleepPageDim").checked);
    $("sleepDimField").classList.toggle("hidden", !dim);
    $("sleepNightField").classList.toggle("hidden", !$("sleepNightOn").checked);
    const frame = $("sleepMode").value === "frame";
    $("sleepFrameFields").classList.toggle("hidden", !frame);
    $("sleepPageField").classList.toggle("hidden", !page);
    $("sleepWakeField").classList.toggle("hidden", !frame && !page);
    $("frameOnHint").classList.toggle("hidden", !frame);
    $("frameOffHint").classList.toggle("hidden", frame);
  }
  /* "After waking show": deck.js sends the pages; a saved id it does not list stays as itself. */
  let wakePages = [];
  function fillPages(id, first, want) {
    const sel = $(id);
    const list = wakePages.slice();
    if (want && !list.some((p) => p.id === want)) list.push({ id: want, name: want });
    sel.innerHTML = first ? '<option value="">' + first + "</option>" : "";
    for (const p of list) {
      const o = document.createElement("option");
      o.value = p.id;
      o.textContent = p.name || p.id;
      sel.appendChild(o);
    }
    sel.value = want || (first ? "" : list.length ? list[0].id : "");
  }
  const fillWakePages = (want) => fillPages("sleepWakePage", "The page in use", want);
  const fillSleepPages = (want) => fillPages("sleepPage", "", want);
  window.snPagesSync = (list) => {
    wakePages = list;
    fillWakePages($("sleepWakePage").value);
    fillSleepPages($("sleepPage").value);
  };
  $("sleepMode").addEventListener("change", updateSleepFields);
  $("sleepNightOn").addEventListener("change", updateSleepFields);
  $("sleepPageDim").addEventListener("change", updateSleepFields);
  function updateNightWakeFields() {
    $("nightWakeFields").classList.toggle("hidden", !$("nightWake").checked);
  }
  $("nightWake").addEventListener("change", updateNightWakeFields);
  /* Entity suggestions from the list cached on the device ("Update from HA" in Pages & tiles). */
  let entityListsLoaded = false;
  async function loadEntityLists() {
    if (entityListsLoaded) return;
    entityListsLoaded = true;
    try {
      const r = await getJson("/api/ha/entities");
      const fill = (id, domains) =>
        ($(id).innerHTML = (r.entities || [])
          .filter((e) => domains.includes(e.id.split(".")[0]))
          .map((e) => '<option value="' + e.id + '">' + (e.name || "").replace(/[<&"]/g, "") + "</option>")
          .join(""));
      fill("presenceList", ["binary_sensor", "person", "device_tracker", "input_boolean", "switch"]);
      fill("ledEntityList", ["input_boolean", "input_number", "light"]);
      fill("encoderEntityList", ["light", "media_player", "climate"]);
    } catch (e) {
      entityListsLoaded = false;
    }
  }
  /* A Hardware card of a module that is off folds to one line: its title and the enable box. */
  const hwFold = (card, on) => $(card).classList.toggle("hw-off", !on);
  /* An entity the save refuses keeps the card open, so the field it names can be seen. */
  const ledEntityBad = () => /^(?!input_boolean\.|input_number\.|light\.)./.test($("ledEntity").value.trim());
  function updateLedFields() {
    hwFold("ledCard", $("ledEnabled").checked || ledEntityBad());
    $("ledFields").classList.toggle("hidden", !$("ledEnabled").checked);
    $("ledNightFields").classList.toggle("hidden", !$("ledNightEnabled").checked);
  }
  /* Live LED preview: the slider drives the real LED while the page is open, so
   a brightness is chosen by looking at the LED rather than by saving and
   re-saving. The device forgets the preview on the next save or on stop. */
  let ledPreviewTimer = null,
    ledPreviewOn = false;
  function sendLedPreview() {
    const fd = new FormData();
    if ($("ledEnabled").checked) fd.append("ledEnabled", "1");
    fd.append("ledPin", $("ledPin").value);
    fd.append("ledBrightness", $("ledBrightness").value);
    ledPreviewOn = true;
    fetch("/led/preview", { method: "POST", body: fd }).catch(() => {});
  }
  function queueLedPreview() {
    if (populating) return;
    clearTimeout(ledPreviewTimer);
    ledPreviewTimer = setTimeout(sendLedPreview, 120);
  }
  function stopLedPreview() {
    clearTimeout(ledPreviewTimer);
    if (!ledPreviewOn) return;
    ledPreviewOn = false;
    const fd = new FormData();
    fd.append("stop", "1");
    fetch("/led/preview", { method: "POST", body: fd }).catch(() => {});
  }
  $("ledEnabled").addEventListener("change", () => {
    updateLedFields();
    queueLedPreview();
  });
  $("ledNightEnabled").addEventListener("change", updateLedFields);
  function updateHapticFields() {
    hwFold("hapticCard", $("hapticEnabled").checked);
    $("hapticFields").classList.toggle("hidden", !$("hapticEnabled").checked);
  }
  $("hapticEnabled").addEventListener("change", updateHapticFields);
  function updateTofFields() {
    hwFold("tofCard", $("tofEnabled").checked);
    $("tofFields").classList.toggle("hidden", !$("tofEnabled").checked);
  }
  $("tofEnabled").addEventListener("change", updateTofFields);
  function updateThsFields() {
    hwFold("thsCard", $("thsEnabled").checked);
    $("thsFields").classList.toggle("hidden", !$("thsEnabled").checked);
  }
  $("thsEnabled").addEventListener("change", updateThsFields);
  /* These only matter while follow is on: greyed, not hidden, so the card keeps its layout.
     A disabled field is not posted and the device keeps its stored value. */
  function updatePrnFollow() {
    const on = $("prnFollow").checked;
    const use = (id, v) => {
      $(id).disabled = !v;
      $(id).closest(".field").classList.toggle("field-off", !v);
    };
    use("prnFollowTurn", on);
    use("prnBack", on);
    use("prnBackMin", on && $("prnBack").value === "min");
  }
  $("prnFollow").addEventListener("change", updatePrnFollow);
  $("prnBack").addEventListener("change", updatePrnFollow);
  /* The device takes whole numbers in range: show what it will store. */
  [
    ["prnFollowTurn", 5, 600, true],
    ["prnBackMin", 1, 240, false],
  ].forEach(([id, min, max, zero]) =>
    $(id).addEventListener("change", (e) => {
      const n = Math.round(+e.target.value) || 0;
      e.target.value = zero && n <= 0 ? 0 : Math.max(min, Math.min(max, n));
    }),
  );
  $("hapticTest").addEventListener("click", async () => {
    const fd = new URLSearchParams();
    ["hapticPin", "hapticStrength", "hapticMs"].forEach((id) => fd.append(id, $(id).value));
    try {
      await getJson("/haptic/test", { method: "POST", body: fd });
    } catch (e) {
      showToast(e.message, true);
    }
  });

  const encoderRows = Array.from({ length: 2 }, (_, i) => {
    const section = $("encoderTemplate").content.firstElementChild.cloneNode(true);
    section.querySelector("[data-encoder-title]").textContent = "Encoder " + (i + 1);
    const fields = {};
    qa("[name]", section).forEach((field) => {
      fields[field.name] = field;
      field.name = "enc" + i + field.name;
      field.disabled = true;
    });
    const entityField = section.querySelector("[data-encoder-entity]");
    const modeHint = section.querySelector("[data-encoder-mode-hint]");
    const setMode = () => {
      const fixed = fields.mode.value === "1";
      entityField.classList.toggle("hidden", !fixed);
      fields.entity.disabled = !fixed;
      const hint = fields.mode.selectedOptions[0]?.dataset.hint || "";
      modeHint.textContent = hint;
      modeHint.classList.toggle("hidden", !hint);
    };
    fields.mode.addEventListener("change", setMode);
    $("encoderRows").appendChild(section);
    return { fields, setMode, status: section.querySelector("[data-encoder-status]") };
  });

  function updateEncoderPopupFields() {
    $("encPopupOpacityVal").textContent = $("encPopupOpacity").value + "%";
    $("encPopupSpeedVal").textContent = (Number($("encPopupSpeed").value) / 100).toFixed(1) + "x";
    $("encPopupHoldVal").textContent = (Number($("encPopupHoldMs").value) / 1000).toFixed(1) + " s";
    $("encPopupAccentField").classList.toggle("hidden", $("encPopupEntityColor").checked);
    ["encPopupStyle", "encPopupAnim"].forEach((id) => {
      const hint = $(id).selectedOptions[0]?.dataset.hint || "";
      $(id + "Hint").textContent = hint;
      $(id + "Hint").classList.toggle("hidden", !hint);
    });
  }
  $("encoderPopup").addEventListener("input", updateEncoderPopupFields);
  ["input", "change"].forEach((type) => {
    $("encPopupPreviewOn").addEventListener(type, (e) => e.stopPropagation());
  });
  $("encPopupPreview").addEventListener("click", async () => {
    const encoder = $("encPopupPreviewOn").value;
    const { fields } = encoderRows[Number(encoder)];
    const body = new URLSearchParams({ encoder, popupY: fields.popupY.value, edge: fields.edge.value });
    qa("input[name], select[name]", $("encoderPopup")).forEach((field) => {
      if (field.type !== "checkbox" || field.checked) body.set(field.name, field.value);
    });
    try {
      await getJson("/encoder/preview", { method: "POST", body });
    } catch (e) {
      showToast(e.message, true);
    }
  });

  function fillEncoders(encoders) {
    const card = $("encoderCard"),
      supported = !!encoders?.supported;
    card.classList.toggle("hidden", !supported);
    qa("input, select, button", card).forEach((field) => (field.disabled = !supported));
    if (!supported) return;
    const p = encoders.popup;
    if (p) {
      setVal("encPopupStyle", p.style ?? 0);
      setVal("encPopupSize", p.size);
      setVal("encPopupOpacity", p.opacity);
      setVal("encPopupSpeed", p.speed ?? 100);
      setVal("encPopupHoldMs", p.holdMs);
      setVal("encPopupAnim", p.anim ?? 0);
      setCheck("encPopupEntityColor", p.entityColor);
      setVal("encPopupAccentColor", "#" + p.accentColor.toString(16).padStart(6, "0"));
    }
    updateEncoderPopupFields();
    encoderRows.forEach(({ fields, setMode, status }, i) => {
      const s = encoders.items[i];
      ["pinA", "pinB", "pinKey"].forEach((key) => {
        const field = fields[key];
        field.replaceChildren(new Option(key === "pinKey" ? "None" : "Choose GPIO", "0"));
        encoders.allowedPins.forEach((pin) => field.add(new Option("GPIO " + pin, pin)));
        field.value = s[key];
      });
      fields.enabled.checked = s.enabled;
      fields.reverse.checked = s.reverse;
      ["mode", "entity", "stepPct", "countsPerDetent", "popupY"].forEach((key) => (fields[key].value = s[key]));
      fields.edge.value = s.edge ?? 0;
      setMode();
      status.textContent = s.enabled ? "Waiting for live counts..." : "Disabled";
    });
    if (encoderStatusVisible()) scheduleStatus(0);
  }
  ["ledBrightness", "ledPin"].forEach((id) => $(id).addEventListener("input", queueLedPreview));

  // Speaker (Hardware page): sound pickers, Test buttons, WAV files.
  const AUDIO_PICKS = ["audioFileFinished", "audioFileError", "audioFileCooled", "audioFileTimer"];
  let audioFiles = [],
    agentVoice = false; /* the agent's voice uses the speaker volume even with the speaker off */
  function updateAudioFields() {
    hwFold("audioCard", $("audioEnabled").checked || agentVoice);
    $("audioFields").classList.toggle("hidden", !$("audioEnabled").checked);
  }
  $("audioEnabled").addEventListener("change", updateAudioFields);

  // AI Agent page: settings, live mic meter and the last conversation.
  let agentTimer = null,
    agentGainTimer = null;
  function updateAgentFields() {
    $("agentFields").classList.toggle("hidden", !$("agentEnabled").checked);
    const ha = $("agentBackend").value === "ha";
    $("agentHaFields").classList.toggle("hidden", !ha);
    $("agentXzFields").classList.toggle("hidden", ha);
  }
  $("agentEnabled").addEventListener("change", updateAgentFields);
  $("agentBackend").addEventListener("change", updateAgentFields);
  function agentMeterPos(db) {
    return Math.max(0, Math.min(100, ((Number(db) + 80) * 100) / 80));
  }
  async function pollAgent() {
    try {
      const d = await getJson("/api/agent?t=" + Date.now());
      const st = d.status || {};
      const on = $("agentEnabled").checked;
      $("agentStateTag").textContent = !on && st.state === "idle" ? "off" : st.state || "--";
      const live = st.state && st.state !== "idle" && st.state !== "error";
      $("agentMeterBar").style.width = (live ? agentMeterPos(st.level) : 0) + "%";
      $("agentMeterFloor").style.left = agentMeterPos(st.floor) + "%";
      if (live)
        $("agentMeterText").textContent =
          "Level " +
          Number(st.level).toFixed(0) +
          " dBFS, room " +
          Number(st.floor).toFixed(0) +
          " dBFS (" +
          (Number(st.level) - Number(st.floor)).toFixed(0) +
          " dB above the room).";
      $("agentMicTest").textContent = st.state === "mic test" ? "Stop the test" : "Test microphones";
      $("agentUser").textContent = st.user || "--";
      $("agentReply").textContent = st.reply || "--";
      $("agentError").textContent = st.error ? "Last error: " + st.error : "";
      $("agentLog").textContent = (st.events || []).join("\n");
    } catch (e) {}
  }
  function agentPolling(on) {
    clearInterval(agentTimer);
    agentTimer = on ? setInterval(pollAgent, 400) : null;
    if (on) pollAgent();
  }
  $("agentMicTest").addEventListener("click", async () => {
    try {
      if ($("agentMicTest").textContent === "Stop the test") await getJson("/api/agent/stop", { method: "POST" });
      else
        await getJson("/api/agent/mictest", {
          method: "POST",
          body: new URLSearchParams({ pga: $("agentPga").value, boost: $("agentBoost").value }),
        });
      pollAgent();
    } catch (e) {
      showToast(e.message, true);
    }
  });
  // Moving a slider during a test changes the gain live; Save keeps it.
  ["agentPga", "agentBoost"].forEach((id) =>
    $(id).addEventListener("input", () => {
      if ($("agentStateTag").textContent !== "mic test") return;
      clearTimeout(agentGainTimer);
      agentGainTimer = setTimeout(() => {
        getJson("/api/agent/gain", {
          method: "POST",
          body: new URLSearchParams({ pga: $("agentPga").value, boost: $("agentBoost").value }),
        }).catch(() => {});
      }, 120);
    }),
  );
  $("agentStart").addEventListener("click", async () => {
    if (dirty) {
      showToast("Save the changes first.", true);
      return;
    }
    try {
      await getJson("/api/agent/start", { method: "POST" });
      pollAgent();
    } catch (e) {
      showToast(e.message, true);
    }
  });
  $("agentStop").addEventListener("click", () => getJson("/api/agent/stop", { method: "POST" }).catch(() => {}));
  const audioPickValues = () => AUDIO_PICKS.map((id) => $(id).value);
  function fillAudioPicks(values) {
    AUDIO_PICKS.forEach((id, i) => {
      const sel = $(id),
        v = values[i] || "";
      sel.innerHTML = "";
      sel.add(new Option("Built-in", ""));
      audioFiles.filter((f) => !f.error).forEach((f) => sel.add(new Option(f.name, f.name)));
      if (v && !audioFiles.some((f) => f.name === v && !f.error)) sel.add(new Option(v + " (missing)", v));
      sel.value = v;
    });
  }
  function audioFileText(f) {
    if (f.error) return f.error;
    return (
      (f.ms / 1000).toFixed(1) +
      " s, " +
      f.rate / 1000 +
      " kHz " +
      (f.channels === 2 ? "stereo" : "mono") +
      ", " +
      fmtBytes(f.size)
    );
  }
  function renderAudioFiles() {
    $("audioFiles").innerHTML = audioFiles.length
      ? audioFiles
          .map(
            (f) =>
              '<div class="audio-file"><span class="audio-file-name"><b>' +
              esc(f.name) +
              "</b><small>" +
              esc(audioFileText(f)) +
              '</small></span><span class="audio-file-btns">' +
              (f.error ? "" : '<button type="button" class="btn" data-audio-play="' + esc(f.name) + '">Play</button>') +
              '<button type="button" class="btn" data-audio-del="' +
              esc(f.name) +
              '">Delete</button></span></div>',
          )
          .join("")
      : '<p class="field-hint">No sound files yet. The built-in sounds are used.</p>';
  }
  async function loadAudio(values) {
    try {
      const d = await getJson("/api/audio?t=" + Date.now());
      audioFiles = d.files || [];
      renderAudioFiles();
      const was = populating;
      populating = true;
      fillAudioPicks(values || audioPickValues());
      populating = was;
      const st = d.status || {};
      $("audioState").textContent = !(config && config.audio && config.audio.enabled)
        ? "disabled"
        : st.night_mute
          ? "quiet (night)"
          : "on";
    } catch (e) {
      showToast(e.message, true);
    }
  }
  async function audioTest(kind, file) {
    const fd = new URLSearchParams({ kind: kind, vol: $("audioVolume").value });
    if (file) fd.append("file", file);
    try {
      await getJson("/api/audio/test", { method: "POST", body: fd });
    } catch (e) {
      showToast(e.message, true);
    }
  }
  document.addEventListener("click", async (e) => {
    const t = e.target.closest("[data-audio-test],[data-audio-play],[data-audio-del]");
    if (!t) return;
    if (t.dataset.audioTest) {
      const k = t.dataset.audioTest,
        pick = {
          finished: "audioFileFinished",
          error: "audioFileError",
          cooled: "audioFileCooled",
          timer: "audioFileTimer",
        }[k];
      audioTest(k, pick ? $(pick).value : "");
    } else if (t.dataset.audioPlay) {
      audioTest("finished", t.dataset.audioPlay);
    } else {
      const name = t.dataset.audioDel;
      if (!confirm("Delete " + name + "?")) return;
      try {
        const d = await getJson("/api/audio/delete", { method: "POST", body: new URLSearchParams({ n: name }) });
        showToast(d.message || "Deleted", false);
        if (config && config.audio)
          ["fileFinished", "fileError", "fileCooled", "fileTimer"].forEach((k) => {
            if (config.audio[k] === name) config.audio[k] = "";
          });
        await loadAudio(audioPickValues().map((v) => (v === name ? "" : v)));
      } catch (err) {
        showToast(err.message, true);
      }
    }
  });
  $("audioPick").addEventListener("click", () => $("audioFile").click());
  $("audioFile").addEventListener("change", async (e) => {
    e.stopPropagation(); /* a picked file is an upload, not an unsaved form change */
    const f = e.target.files[0];
    e.target.value = "";
    if (!f) return;
    const base = f.name
      .toLowerCase()
      .replace(/\.wave?$/, "")
      .replace(/[^a-z0-9._-]+/g, "-")
      .slice(0, 35);
    const name = (base || "sound") + ".wav";
    const fd = new FormData();
    fd.append("sound", f, name);
    $("audioPick").disabled = true;
    try {
      const d = await getJson("/api/audio/upload?n=" + encodeURIComponent(name), { method: "POST", body: fd });
      showToast(d.message || "Sound stored", false);
      await loadAudio();
    } catch (err) {
      showToast(err.message, true);
    } finally {
      $("audioPick").disabled = false;
    }
  });

  function renderChips(target, metrics) {
    const el = $(target);
    if (!metrics || !metrics.length) {
      el.innerHTML = '<span class="chip-empty">Waiting for the PC companion.</span>';
      return;
    }
    el.innerHTML = metrics
      .map(
        (m) =>
          '<span class="chip"><b>' +
          esc(m.name) +
          "</b><small>" +
          esc(m.value == null ? "" : m.value) +
          " " +
          esc(m.unit) +
          "</small></span>",
      )
      .join("");
  }
  /* The PC page's values, every 3 s while it is open. */
  async function refreshMetrics() {
    if (document.hidden || document.querySelector(".page.active")?.dataset.page !== "pc") return;
    try {
      renderChips("pcMetrics", (await getJson("/api/config")).metrics);
    } catch (e) {}
  }
  setInterval(refreshMetrics, 3000);
  function metricById(id) {
    return (config.metrics || []).find((m) => Number(m.id) === Number(id));
  }

  function fillConfig(c) {
    config = c;
    pageVersion = pageVersion || c.version;
    populating = true;
    $("topVersion").textContent = "v" + c.version;
    $("aboutVersion").textContent = "v" + c.version;
    $("aboutBoard").textContent = c.board;
    $("maintVersion").textContent = c.version;
    $("maintBoard").textContent = c.board;
    $("maintIp").textContent = c.ip || "--";
    setVal("rotation", c.display.rotation);
    if (window.dkOriSync) window.dkOriSync(c.display.rotation);
    setVal("theme", c.display.theme || 0);
    setVal("tileFx", c.display.tileFx || 0);
    FX_IDS.forEach((id) => setVal(id, c.display[id] || 0));
    setVal("brightness", c.display.brightness);
    setVal("tempScale", c.display.tempScale);
    setVal("powerScale", c.display.powerScale);
    setVal("warnThreshold", c.display.warnThreshold);
    setVal("wallEvery", c.display.wallEvery ?? 5);
    setVal("wallOrder", c.display.wallOrder ?? 0);
    setVal("wallSource", c.display.wallSource ?? (c.display.wallDaily ? 1 : 0));
    setVal("wallFollow", (c.display.wallFollow ?? true) ? 1 : 0);
    const hm = (m) => String(Math.floor(m / 60)).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0");
    setVal("nightWall", c.display.nightWall ?? 0);
    setVal("nightBy", c.display.nightBy ?? 0);
    setVal("nightFrom", hm(c.display.nightFromMinute ?? 1140));
    setVal("nightTo", hm(c.display.nightToMinute ?? 420));
    updateNightWallFields();
    setCheck("sdCard", c.display.sdCard ?? false);
    $("sdSave").disabled = true;
    setVal("dailyMax", c.display.dailyMax ?? 100);
    setWallSource(c.display.wallSource ?? (c.display.wallDaily ? 1 : 0));
    setVal("dailyOrient", c.display.dailyOrient ?? 0);
    setVal("dailyCount", c.display.dailyCount ?? 12);
    setVal("dailyHour", c.display.dailyHour ?? 3);
    updateDailyFields();
    dailyStatus();
    setVal("glassTint", c.display.glassTint);
    setVal("glassBlur", c.display.glassBlur);
    setVal("glassDim", c.display.glassDim);
    setVal("glassEdge", c.display.glassEdge || 0);
    setVal("glassBend", c.display.glassBend);
    updateGlassEdge();
    setVal("glassOn", c.display.glassOn || 80);
    setCheck("glassAutoText", c.display.glassAutoText === true);
    updateGlassFields();
    updateFxFields();
    setCheck("smoothCharts", c.display.smoothCharts !== false);
    setCheck("printerFx", c.display.printerFx !== false);
    {
      if (c.deck && !window.snDeck) {
        window.snDeck = 1;
        const s = document.createElement("script");
        s.src = "/deck.js";
        document.head.appendChild(s);
      }
    }
    const b = c.backlight || {};
    setCheck("nightEnabled", b.nightEnabled);
    setVal("nightBrightness", b.nightBrightness == null ? 32 : b.nightBrightness);
    setVal("nightStart", b.nightStart || "22:00");
    setVal("nightEnd", b.nightEnd || "07:00");
    updateNightFields();
    const l = c.led || {};
    setCheck("ledEnabled", l.enabled);
    setVal("ledPin", l.pin == null ? 0 : l.pin);
    setVal("ledBrightness", l.brightness == null ? 160 : l.brightness);
    setCheck("ledNightEnabled", l.nightEnabled);
    setVal("ledNightBrightness", l.nightBrightness == null ? 24 : l.nightBrightness);
    setVal("ledNightStart", l.nightStart || "22:00");
    setVal("ledNightEnd", l.nightEnd || "07:00");
    setCheck("ledFollowDisplay", l.followDisplay);
    setCheck("ledOfflineOff", l.offlineOff);
    $("ledAllowedPins").textContent = (l.allowedPins || []).join(", ") || "none";
    const hp = c.haptic || {};
    setCheck("hapticEnabled", hp.enabled);
    setVal("hapticPin", hp.pin == null ? 0 : hp.pin);
    setVal("hapticStrength", hp.strength == null ? 100 : hp.strength);
    setVal("hapticMs", hp.pulseMs == null ? 40 : hp.pulseMs);
    $("hapticAllowedPins").textContent = $("ledAllowedPins").textContent;
    updateHapticFields();
    const tof = c.tof || {};
    setCheck("tofEnabled", tof.enabled);
    const tofAllowed = l.allowedPins || [];
    ["tofSda", "tofScl"].forEach((id) => {
      const field = $(id);
      field.replaceChildren(new Option("Choose GPIO", "0"));
      tofAllowed.forEach((pin) => field.add(new Option("GPIO " + pin, pin)));
    });
    setVal("tofSda", tof.sdaPin == null ? 0 : tof.sdaPin);
    setVal("tofScl", tof.sclPin == null ? 0 : tof.sclPin);
    updateTofFields();
    const ths = c.tempHum || {};
    setCheck("thsEnabled", ths.enabled);
    const thsAllowed = l.allowedPins || [];
    const thsPinField = $("thsPin");
    thsPinField.replaceChildren(new Option("Choose GPIO", "0"));
    thsAllowed.forEach((pin) => thsPinField.add(new Option("GPIO " + pin, pin)));
    setVal("thsPin", ths.pin == null ? 0 : ths.pin);
    setVal("thsModel", ths.model == null ? 0 : ths.model);
    updateThsFields();
    fillEncoders(c.encoders);
    const au = c.audio || {};
    setCheck("audioEnabled", au.enabled);
    setVal("audioVolume", au.volume == null ? 94 : au.volume);
    setVal("audioWakeMs", au.wakeMs == null ? "" : au.wakeMs);
    setVal("audioKeepOnMs", au.keepOnMs == null ? "" : au.keepOnMs);
    setCheck("audioNight", au.nightMute !== false);
    setCheck("audioClick", au.click);
    setCheck("audioFinished", au.finished !== false);
    setCheck("audioError", au.error !== false);
    setCheck("audioCooled", au.cooled !== false);
    setCheck("audioTimer", au.timer !== false);
    fillAudioPicks([au.fileFinished, au.fileError, au.fileCooled, au.fileTimer]);
    $("audioState").textContent = au.enabled ? "on" : "disabled";
    const ag = c.agent || {};
    $("audioVolumeAgent").classList.toggle("hidden", !ag.mic);
    agentVoice = !!(ag.mic && ag.enabled);
    updateAudioFields();
    setCheck("agentEnabled", ag.enabled);
    setVal("agentBackend", ag.backend === "ha" ? "ha" : "xiaozhi");
    setVal("agentPipeline", ag.pipeline || "");
    setVal("agentUrl", ag.url || "");
    setVal("agentToken", "");
    $("agentToken").placeholder = ag.tokenSet ? "unchanged" : "none";
    setCheck("agentTokenClear", false);
    setVal("agentPga", ag.pga == null ? 12 : ag.pga);
    setVal("agentBoost", ag.boost == null ? 6 : ag.boost);
    setVal("agentPause", ag.endPauseMs || 1100);
    setVal("agentIdle", ag.idleSec || 8);
    setCheck("agentChimes", ag.chimes !== false);
    updateAgentFields();
    setVal("ledEntity", l.entity || "");
    updateLedFields();
    window.snLedEntity = l.entity || "";
    if (window.dkLedSync) window.dkLedSync();
    const p = c.presence || {};
    setVal("sleepMin", p.sleep || 0);
    setVal("sleepMode", p.frame ? "frame" : p.page ? "page" : p.dim ? "dim" : "off");
    fillSleepPages(p.pageId || "");
    setVal("frameEvery", p.frameEvery || 5);
    setVal("frameSource", p.frameSource || 0);
    setCheck("frameClock", p.frameClock !== false);
    setVal("frameCorner", p.frameCorner || 0);
    setVal("frameSize", p.frameLarge ? 1 : 0);
    setCheck("frameWeather", !!p.frameWeather);
    updateFrameClockFields();
    setCheck("frameAnim", p.frameAnim !== false);
    setVal("sleepDim", p.dim || 10);
    setCheck("sleepPageDim", !p.frame && p.page && p.dim > 0);
    fillWakePages(p.wakePage || "");
    setCheck("sleepNightOn", p.nightDim != null);
    setVal("sleepNightDim", p.nightDim == null ? 5 : p.nightDim);
    for (let i = 0; i < 4; i++) setVal("presence" + i, (p.entities || [])[i] || "");
    setCheck("presencePc", p.pc);
    setCheck("presencePrinting", p.printing);
    setCheck("nightWake", p.nightWake);
    setVal("nightWakeLevel", p.nightWakeLevel == null ? 128 : p.nightWakeLevel);
    updateSleepFields();
    updateNightWakeFields();
    const adv = c.advanced || {};
    window.snHa = adv.featHa !== false;
    window.snPc = adv.featPc !== false;
    window.snPrn = !!adv.printers;
    window.snAgent = !!ag.mic && adv.featAgent !== false;
    setCheck("featHa", window.snHa);
    setCheck("featPc", window.snPc);
    setCheck("printersEnabled", window.snPrn);
    setCheck("featAgent", adv.featAgent !== false);
    $("featAgentRow").classList.toggle("hidden", !ag.mic);
    $("navHa").classList.toggle("hidden", !window.snHa);
    $("navPc").classList.toggle("hidden", !window.snPc);
    $("navPrinters").classList.toggle("hidden", !(c.deck && window.snPrn));
    $("navAgent").classList.toggle("hidden", !window.snAgent);
    setCheck("weather60", adv.weather60);
    setCheck("charts60", adv.charts60);
    setCheck("clock60", adv.clock60);
    setCheck("smoothDisplay", adv.smoothDisplay);
    $("smoothDisplayRow").classList.toggle("hidden", !adv.smoothDisplayOption);
    $("fps60Card").classList.toggle("hidden", !adv.fps60);
    setVal("quickPanel", adv.quickPanel || "open");
    // A time set by a backup that the list lacks stays selectable.
    const home = String(adv.homeAfterS || 0),
      homeSel = $("homeAfterS");
    if (homeSel && ![...homeSel.options].some((o) => o.value === home))
      homeSel.add(new Option("After " + home + " seconds without a touch", home));
    setVal("homeAfterS", home);
    setVal("notifyLook", adv.notifyLook || "banner");
    $("language").innerHTML = (adv.languages || [{ code: "en", name: "English" }])
      .map((l) => '<option value="' + l.code + '">' + l.name + "</option>")
      .join("");
    setVal("language", adv.language || "en");
    setCheck("showHeader", adv.header !== false);
    setVal("headerWas", adv.header !== false ? "1" : "0");
    setCheck("pageDots", adv.dots !== false);
    setCheck("cardIds", adv.cardIds !== false);
    setCheck("pageSwipe", adv.swipe !== false);
    if (window.dkHeaderSync) window.dkHeaderSync(adv.header !== false);
    const mqtt = c.mqtt || {};
    setCheck("mqttEnabled", mqtt.enabled);
    setVal("mqttHost", mqtt.host || "");
    setVal("mqttPort", mqtt.port || 1883);
    setVal("mqttUser", mqtt.user || "");
    setVal("mqttPass", "");
    $("mqttPass").placeholder = mqtt.has_pass ? "unchanged" : "";
    setCheck("mqttClearPass", false);
    setVal("mqttPrefix", mqtt.prefix || "homeassistant");
    {
      const pr = c.printers || {};
      setCheck("prnErrors", pr.errors !== false);
      setCheck("prnErrorsAll", !!pr.errorsAll);
      setCheck("prnErrorWake", pr.errorWake !== false);
      setCheck("prnFollow", !!pr.follow);
      setVal("prnFollowTurn", String(pr.followTurn || 0));
      setVal("prnBack", pr.followBack ? "min" : "cool");
      setVal("prnBackMin", String(pr.followBack || 5));
      updatePrnFollow();
      setCheck("prnCool", pr.coolAlert !== false);
      setVal("prnCoolTemp", pr.coolTemp || 35);
      setVal("prnKwhPrice", pr.kwhPrice ? String(pr.kwhPrice) : "");
      setVal("prnCurrency", pr.currency || "");
    }
    if (window.dkPrnSync) window.dkPrnSync();
    setVal("timeFormat", c.clock.use24h ? "24" : "12");
    setVal("timeSource", c.clock.source === "ha" ? "ha" : "ntp");
    browserTimezone(c.clock);
    setVal("timezone", c.clock.timezone || "");
    const tz = qa("#timezonePreset option").find((o) => o.value === (c.clock.timezone || ""));
    setVal("timezonePreset", tz ? tz.value : "");
    const pin = !!c.security?.pin;
    $("pinState").textContent = pin
      ? "A PIN is set. Enter it to save a change here. Changing the PIN signs the other browsers out."
      : "No PIN is set: everyone on the network can open this portal.";
    ["pinCurrent", "pinNew", "pinRepeat"].forEach((id) => setVal(id, ""));
    setCheck("pinRemove", false);
    setVal("editLock", c.security?.edit || "ask");
    setVal("pinRelock", c.security?.relock || "idle");
    ["pinCurrentField", "pinRemoveRow", "signOutRow"].forEach((id) => $(id).classList.toggle("hidden", !pin));
    $("pinNewFields").classList.remove("hidden");
    setVal("wifiSsid", c.network.ssid || "");
    setVal("wifiPass", "");
    setVal("hostname", c.network.hostname || "touchdeck");
    setCheck("mdns", c.network.mdns);
    setCheck("showIp", c.network.showIp);
    setVal("ipMode", c.network.dhcp ? "dhcp" : "static");
    setVal("staticIp", c.network.staticIp || "");
    setVal("gateway", c.network.gateway || "");
    setVal("subnet", c.network.subnet || "");
    setVal("dns", c.network.dns || "");
    $("staticFields").classList.toggle("hidden", c.network.dhcp);
    renderChips("pcMetrics", c.metrics);
    updateRangeLabels();
    populating = false;
    dirty = false;
    if (document.querySelector(".nav-item.active.hidden")) showPage("deck");
    updateSaveBar();
  }

  /* This browser's timezone as a POSIX rule: a preset with the same rule, else built from its clock changes. */
  function posixTimezone() {
    const STEP = 1800000;
    const off = (t) => -new Date(t).getTimezoneOffset();
    const num = (m) => Math.floor(Math.abs(m) / 60) + (m % 60 ? ":" + String(Math.abs(m) % 60).padStart(2, "0") : "");
    const posix = (m) => (m > 0 ? "-" : "") + num(m);
    const name = (m) => {
      const a = Math.abs(m);
      const two = (v) => String(v).padStart(2, "0");
      return "<" + (m < 0 ? "-" : "+") + two(Math.floor(a / 60)) + (a % 60 ? two(a % 60) : "") + ">";
    };
    const year = new Date().getFullYear();
    const found = [];
    for (let y = year; y < year + 6; y++) {
      const list = [];
      for (let t = Date.UTC(y, 0, 1), end = Date.UTC(y + 1, 0, 1); t < end; t += STEP)
        if (off(t) !== off(t - STEP)) list.push(t);
      found.push(list);
    }
    const fixed = off(Date.now());
    const plain = fixed ? name(fixed) + posix(fixed) : "UTC0";
    if (found.some((list) => list.length !== 2)) return plain;
    /* The change to (up) or from summer time, when every year follows one rule. */
    const side = (up) => {
      const days = [];
      for (const list of found) {
        const t = list.find((v) => off(v) > off(v - STEP) === up);
        if (!t) return null;
        const old = off(t - STEP);
        const d = new Date(t + old * 60000); /* wall time before the change, in UTC fields */
        const last = new Date(Date.UTC(d.getUTCFullYear(), d.getUTCMonth() + 1, 0)).getUTCDate();
        days.push({
          key: [d.getUTCMonth() + 1, d.getUTCDay(), d.getUTCHours() * 60 + d.getUTCMinutes(), old, off(t)].join(),
          month: d.getUTCMonth() + 1,
          week: Math.ceil(d.getUTCDate() / 7),
          last: last - d.getUTCDate() < 7,
          day: d.getUTCDay(),
          at: d.getUTCHours() * 60 + d.getUTCMinutes(),
          old,
          next: off(t),
        });
      }
      const a = days[0];
      const week = days.every((v) => v.last) ? 5 : days.every((v) => v.week === a.week) ? a.week : 0;
      if (!week || days.some((v) => v.key !== a.key)) return null;
      return { rule: ",M" + a.month + "." + week + "." + a.day + "/" + num(a.at), old: a.old, next: a.next };
    };
    const up = side(true);
    const down = side(false);
    if (!up || !down) return plain;
    const hour = up.next - up.old === 60;
    const preset = qa("#timezonePreset option").find((v) => {
      const p = v.value.match(/^[A-Z]+(-?[0-9]+)[A-Z]+(,.*)$/);
      return hour && p && p[1] === posix(up.old) && p[2] === up.rule + down.rule;
    });
    if (preset) return preset.value;
    return name(up.old) + posix(up.old) + name(up.next) + (hour ? "" : posix(up.next)) + up.rule + down.rule;
  }
  /* A new deck has no timezone (clock in UTC): the first browser that opens the portal sets its own. */
  let timezoneSent = false;
  function browserTimezone(clock) {
    if (clock.timezone || timezoneSent) return;
    timezoneSent = true;
    clock.timezone = posixTimezone();
    getJson("/save/clock", { method: "POST", body: new URLSearchParams({ timezone: clock.timezone }) })
      .then(() => showToast("Timezone set from this browser", false))
      .catch(() => {});
  }

  $("ipMode").addEventListener("change", () =>
    $("staticFields").classList.toggle("hidden", $("ipMode").value !== "static"),
  );
  /* A typed rule picks its preset, or Custom. */
  $("timezone").addEventListener("input", () => {
    const v = $("timezone").value.trim();
    setVal("timezonePreset", qa("#timezonePreset option").some((o) => o.value && o.value === v) ? v : "");
  });
  $("timezonePreset").addEventListener("change", () => {
    if ($("timezonePreset").value) setVal("timezone", $("timezonePreset").value);
    markDirty();
  });

  async function loadConfig() {
    try {
      const c = await getJson("/api/config?t=" + Date.now());
      fillConfig(c);
      return true;
    } catch (e) {
      showToast(e.message, true);
      return false;
    }
  }
  /* URLSearchParams, NOT FormData: a multipart POST goes through the ESP32 WebServer's _parseForm, which allocates a FIXED RequestArgument[32] for post args and drops the connection past it (ERR_EMPTY_RESPONSE, no crash). The layout form alone posts 42 fields for 8 slots. Urlencoded uses _parseArguments, which sizes itself from the body. Keep this urlencoded, and keep file uploads (backup import, OTA) on their own handlers. */
  async function saveActive() {
    const f = activeForm();
    if (!f || saving) return false;
    /* Unloaded fields would post as empty and switch things off. */
    if (!config) {
      showToast("Settings are not loaded yet. Reload the page.", true);
      return false;
    }
    const x = pageExtra(),
      xDirty = !!(x && x.dirty());
    try {
      saving = true;
      $("saveBtn").disabled = true;
      if (xDirty && !(await x.save())) return false;
      if (xDirty && !dirty) {
        updateSaveBar();
        showToast("Settings saved", false);
        return true;
      }
      const rev = formRev,
        body = new URLSearchParams(new FormData(f));
      /* Sent only when picked: the deck may have raised it since to fit the card. */
      if (body.get("dailyMax") === String(config.display.dailyMax)) body.delete("dailyMax");
      const data = await getJson(f.dataset.endpoint, {
        method: "POST",
        body: body,
      });
      if (body.has("dailyMax")) config.display.dailyMax = +body.get("dailyMax");
      ledPreviewOn = false; // the save re-inits the LED, which drops the preview server-side
      /* Edited while it was sent: keep those edits, no reload over them. */
      const newer = formRev !== rev && !data.restarting;
      dirty = newer;
      updateSaveBar();
      showToast(newer ? "Saved; the newer changes are not saved yet" : data.message || "Settings saved", false);
      if (newer) {
        return true;
      } else if (data.restarting) {
        $("saveBtnText").textContent = "Restarting...";
        setTimeout(() => location.reload(), 5000);
      } else {
        await loadConfig();
      }
      return true;
    } catch (e) {
      showToast(e.message, true);
      return false;
    } finally {
      saving = false;
      $("saveBtn").disabled = false;
    }
  }
  $("saveBtn").addEventListener("click", saveActive);
  $("revertBtn").addEventListener("click", async () => {
    const x = pageExtra();
    const ask = x && x.revertAsk && x.revertAsk();
    if (ask && !confirm(ask)) return;
    if (x) await x.revert();
    await loadConfig();
  });
  $("pinRemove").addEventListener("change", (e) => $("pinNewFields").classList.toggle("hidden", e.target.checked));
  $("signOut").addEventListener("click", async () => {
    try {
      await getJson("/auth/logout", { method: "POST" });
      location.reload();
    } catch (e) {
      showToast(e.message, true);
    }
  });

  function pcStatusText(code) {
    return { 1: "OK", 2: "Sensor API error", 3: "LHM offline", 4: "LHM starting" }[code] || "Waiting for telemetry";
  }
  let statusTimer = 0,
    statusBusy = false,
    apRouted = false;
  function encoderStatusVisible() {
    return (
      config?.encoders?.supported &&
      !document.hidden &&
      document.querySelector(".page.active")?.dataset.page === "hardware"
    );
  }
  function scheduleStatus(delay) {
    clearTimeout(statusTimer);
    statusTimer = setTimeout(pollStatus, delay);
  }
  document.addEventListener("visibilitychange", () => scheduleStatus(encoderStatusVisible() ? 0 : 2000));

  async function pollStatus() {
    if (statusBusy) return;
    statusBusy = true;
    const started = Date.now();
    try {
      const s = await getJson("/api/status?t=" + Date.now());
      if (encoderStatusVisible()) {
        encoderRows.forEach(({ status }, i) => {
          const live = s.encoders?.[i],
            saved = config.encoders.items[i];
          if (!live || !saved.enabled) return;
          const detents = Math.trunc(live.count / saved.countsPerDetent);
          const key = saved.pinKey ? (live.key ? "pressed" : "released") : "none";
          const text = "Count " + live.count + " | Detents " + detents + " | Key " + key;
          if (status.textContent !== text) status.textContent = text;
        });
      }
      // Another firmware runs now, also when the deck went back by itself.
      if (pageVersion && s.version !== pageVersion && !dirty) return location.reload();
      $("srLed").classList.remove("offline");
      $("srTitle").textContent = s.ap_mode ? "setup access point" : "device online";
      // Setup access point: the WiFi form first, once per visit.
      if (s.ap_mode && !apRouted) {
        apRouted = true;
        showPage("network");
      }
      $("srIp").textContent = s.ip || "--";
      $("srHost").textContent = (s.hostname || "touchdeck") + ".local";
      $("srPc").textContent = s.pc_online ? "online, " + s.metric_count + " metrics" : "offline";
      $("srHa").textContent = s.ha_link || "--";
      $("pcStateTag").textContent = s.pc_online ? "online" : "offline";
      $("pcOffNote").classList.toggle("hidden", !!s.pc_online);
      $("pcFacts").classList.toggle("hidden", !s.pc_online);
      $("pcMetrics").classList.toggle("hidden", !s.pc_online);
      $("pcOffAddr").textContent = (s.hostname || "touchdeck") + ".local" + (s.ip ? " or " + s.ip : "");
      $("factPcs").textContent = s.pcs_online ?? "--";
      $("factPcStatus").textContent = pcStatusText(s.pc_status);
      $("factTimestamp").textContent = s.timestamp || "--";
      $("factMetricCount").textContent = s.metric_count;
      const mqtt = s.mqtt || {};
      $("mqttStatus").textContent = (mqtt.state || "off") + (mqtt.error ? " - " + mqtt.error : "");
      $("diagHeap").textContent = fmtBytes(s.free_heap);
      $("diagBlock").textContent = fmtBytes(s.max_block);
      $("diagRssi").textContent = s.rssi + " dBm";
      $("diagUptime").textContent = fmtUptime(s.uptime_seconds);
      $("maintIp").textContent = s.ip || "--";
      showCoproc(s.coprocessor);
      const pct = Math.round((Number(s.backlight || 0) * 100) / 255);
      $("backlightState").textContent = s.manual_display_off
        ? "screen off"
        : s.night_wake
          ? "night wake " + pct + "%"
          : s.night_active
            ? "night " + pct + "%"
            : !s.time_valid && $("nightEnabled").checked
              ? "day / time pending"
              : "day " + pct + "%";
      if ($("timeSourceState")) {
        const age = Number(s.time_ha_age);
        $("timeSourceState").textContent =
          s.time_source !== "ha"
            ? ""
            : s.time_ha_error
              ? "Home Assistant time: " + s.time_ha_error
              : age >= 0
                ? "Last set from Home Assistant " + (age < 90 ? "just now" : Math.round(age / 60) + " min ago")
                : "Waiting for Home Assistant";
      }
      const pr = s.presence || {};
      $("sleepState").textContent = !pr.sleep_min
        ? "off"
        : pr.asleep
          ? "asleep"
          : pr.present
            ? "present"
            : "sleeps in " + Math.max(0, Math.ceil((pr.sleep_min * 60 - pr.idle_s) / 60)) + " min";
      if ($("ledState"))
        $("ledState").textContent = !s.led_enabled
          ? "disabled"
          : !s.led_pin_valid
            ? "invalid pin"
            : Number(s.led_duty) === 0
              ? "off"
              : (s.led_night ? "night " : "") + Math.round((Number(s.led_duty) * 100) / 255) + "%";
    } catch (e) {
      $("srLed").classList.add("offline");
      $("srTitle").textContent = "device unavailable";
      if (encoderStatusVisible()) {
        encoderRows.forEach(({ status }, i) => {
          if (config.encoders.items[i].enabled) status.textContent = "Live counts unavailable";
        });
      }
    } finally {
      statusBusy = false;
      const interval = encoderStatusVisible() ? 500 : 2000;
      scheduleStatus(Math.max(0, interval - (Date.now() - started)));
    }
  }

  /* Up to 1.8 MB over WiFi, so only on request. */
  async function refreshPreview() {
    if (previewBusy) return;
    previewBusy = true;
    $("previewNow").disabled = true;
    try {
      const r = await fetch("/screen_live.bmp?t=" + Date.now());
      if (!r.ok) throw new Error("Screenshot failed: " + r.status);
      const img = $("screenPreview"),
        old = img.src;
      img.src = $("previewSave").href = URL.createObjectURL(await r.blob());
      if (old) URL.revokeObjectURL(old);
      await img.decode();
      $("previewShell").style.setProperty("--shell-ar", img.naturalWidth + "/" + img.naturalHeight);
      $("previewSize").textContent = img.naturalWidth + " x " + img.naturalHeight;
      ["previewShell", "previewSave"].forEach((id) => $(id).classList.remove("hidden"));
    } catch (e) {
      showToast(e.message, true);
    } finally {
      previewBusy = false;
      $("previewNow").disabled = false;
    }
  }
  $("previewNow").addEventListener("click", refreshPreview);

  function uploadFirmware(file) {
    if (!file || !file.name.toLowerCase().endsWith(".bin")) {
      showToast("Choose a firmware .bin file", true);
      return;
    }
    const fd = new FormData();
    fd.append("firmware", file);
    const xhr = new XMLHttpRequest();
    $("otaProgress").classList.add("show");
    $("otaBar").style.width = "0%";
    $("otaText").textContent = "Starting upload...";
    xhr.upload.onprogress = (e) => {
      if (e.lengthComputable) {
        const p = Math.round((e.loaded * 100) / e.total);
        $("otaBar").style.width = p + "%";
        $("otaText").textContent = "Uploading " + p + "%";
      }
    };
    xhr.onload = () => {
      let data = {};
      try {
        data = JSON.parse(xhr.responseText);
      } catch (e) {}
      if (xhr.status >= 200 && xhr.status < 300) {
        $("otaBar").style.width = "100%";
        $("otaText").textContent = "Update complete. Device is restarting.";
        showToast(data.message || "Firmware installed", false);
      } else {
        $("otaText").textContent = data.message || "Update failed";
        refreshFirmware();
        showToast($("otaText").textContent, true);
      }
    };
    xhr.onerror = () => {
      showToast("Firmware upload failed", true);
      $("otaText").textContent = "Upload failed";
    };
    xhr.open("POST", "/ota/upload");
    xhr.send(fd);
  }
  /* Firmware versions: the browser asks GitHub, the deck downloads and checks the file. */
  let fwInfo = {},
    fwList = [];
  /* 1.9.0-beta2 < 1.9.0-beta10 < 1.9.0-rc1 < 1.9.0 */
  function fwNewer(a, b) {
    const key = (v) => {
      const [main, pre] = v.split("-");
      return [...main.split(".").map(Number), pre ? pre.replace(/\d/g, "") : "~", Number((pre || "").replace(/\D/g, ""))];
    };
    const x = key(a),
      y = key(b);
    const i = x.findIndex((n, k) => n !== y[k]);
    return i >= 0 && x[i] > y[i];
  }
  async function refreshFirmware() {
    try {
      fwInfo = await getJson("/api/update");
    } catch (e) {
      return;
    }
    $("fwOnline").classList.toggle("hidden", fwInfo.suffix == null);
    const prev = fwInfo.previous;
    $("fwBack").classList.toggle("hidden", !prev);
    if (prev) {
      const name = prev.version ? "Version " + prev.version : "An older version";
      $("fwBackText").textContent = prev.failed
        ? name + " did not run for a full minute after the update, so the deck went back to this one."
        : name + " is still on the deck. Going back takes a few seconds and needs no download.";
      $("fwPrevious").classList.toggle("hidden", prev.failed);
    }
    $("fwLayouts").innerHTML = fwInfo.layouts
      .map(
        (l) =>
          '<p class="maintenance-copy">Copy of the pages and tiles from version ' +
          esc(l.version) +
          (l.time > 1700000000 ? ", " + new Date(l.time * 1000).toLocaleString() : "") +
          '. <button type="button" class="browse" data-layout="' +
          esc(l.slot) +
          '">Restore</button></p>',
      )
      .join("");
  }
  /* The deck answers nothing while it installs: wait for the new start or the error. */
  async function waitForFirmware() {
    const started = Date.now();
    while (Date.now() - started < 300000) {
      await new Promise((r) => setTimeout(r, 2000));
      try {
        const opt = { signal: AbortSignal.timeout(5000), cache: "no-store" };
        const s = await getJson("/api/status", opt);
        if (s.uptime_seconds * 1000 < Date.now() - started) return location.reload();
        const error = (await getJson("/api/update", opt)).error;
        if (error) throw new Error("Update failed: " + error);
      } catch (e) {
        if (e.message.startsWith("Update failed")) throw e;
      }
    }
    throw new Error("The deck did not come back. Check its screen.");
  }
  function showFwChoice() {
    const r = fwList[$("fwVersion").value];
    $("fwNotes").href = r.html_url;
    $("fwInstall").disabled = r.version === config.version;
    $("fwState").textContent =
      r.version === config.version
        ? "This version is installed."
        : fwNewer(r.version, config.version)
          ? r.version + " is available."
          : "An older version may not accept the present pages and tiles; the deck keeps a copy of them." +
            (fwNewer("1.9.0", r.version) && !r.version.startsWith("1.9.0")
              ? " Versions before 1.9.0 have no online update: the way back is a firmware file from GitHub."
              : "");
  }
  $("fwCheck").addEventListener("click", async () => {
    $("fwCheck").disabled = true;
    $("fwState").textContent = "Checking...";
    try {
      const r = await fetch("https://api.github.com/repos/Keralots/TouchDeck/releases?per_page=30");
      if (!r.ok) throw new Error("GitHub answered " + r.status);
      fwList = (await r.json()).flatMap((rel) => {
        const name = "TouchDeck-" + rel.tag_name + fwInfo.suffix + "-ota.bin";
        const file = rel.assets.find((a) => a.name === name && (a.digest || "").startsWith("sha256:"));
        return file ? [{ ...rel, version: rel.tag_name.slice(1), sha256: file.digest.slice(7) }] : [];
      });
      if (!fwList.length) throw new Error("No version for this board");
      fwList.sort((a, b) => (fwNewer(a.version, b.version) ? -1 : 1));
      $("fwVersion").innerHTML = fwList
        .map(
          (v, i) =>
            '<option value="' + i + '">' + esc(v.version) + (v.prerelease ? " (beta)" : "") +
            (v.version === config.version ? " (installed)" : "") + "</option>",
        )
        .join("");
      $("fwVersion").value = Math.max(
        0,
        fwList.findIndex((v) => !v.prerelease),
      );
      $("fwPick").classList.remove("hidden");
      showFwChoice();
    } catch (e) {
      $("fwState").textContent = "Check failed: " + e.message;
    } finally {
      $("fwCheck").disabled = false;
    }
  });
  $("fwVersion").addEventListener("change", showFwChoice);
  $("fwInstall").addEventListener("click", async () => {
    const r = fwList[$("fwVersion").value];
    if (!confirm("Install version " + r.version + " and restart the deck? Settings stay.")) return;
    $("fwInstall").disabled = $("fwVersion").disabled = $("fwCheck").disabled = true;
    try {
      const body = new URLSearchParams({ version: r.version, sha256: r.sha256 });
      const data = await getJson("/api/update/install", { method: "POST", body });
      $("fwState").textContent = data.message;
      await waitForFirmware();
    } catch (e) {
      $("fwState").textContent = e.message;
      showToast(e.message, true);
      $("fwInstall").disabled = $("fwVersion").disabled = $("fwCheck").disabled = false;
      refreshFirmware();
    }
  });
  $("fwPrevious").addEventListener("click", async () => {
    if (
      !confirm(
        "Restart into the previous version? It may not accept the present pages and tiles; the deck keeps a copy of them.",
      )
    )
      return;
    try {
      $("fwPrevious").disabled = true;
      showToast((await getJson("/api/update/previous", { method: "POST" })).message, false);
      await waitForFirmware();
    } catch (e) {
      showToast(e.message, true);
      $("fwPrevious").disabled = false;
    }
  });
  $("fwLayouts").addEventListener("click", async (e) => {
    const slot = e.target.dataset.layout;
    if (!slot || !confirm("Replace the present pages and tiles with this copy?")) return;
    try {
      const copy = await getJson("/api/update/layout?slot=" + slot);
      await getJson("/api/deck", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(copy.deck),
      });
      location.reload();
    } catch (e2) {
      showToast(e2.message, true);
    }
  });
  refreshFirmware();

  $("otaBrowse").addEventListener("click", () => $("otaFile").click());
  $("otaFile").addEventListener("change", () => uploadFirmware($("otaFile").files[0]));
  ["dragenter", "dragover"].forEach((n) =>
    $("otaDrop").addEventListener(n, (e) => {
      e.preventDefault();
      $("otaDrop").classList.add("drag");
    }),
  );
  ["dragleave", "drop"].forEach((n) =>
    $("otaDrop").addEventListener(n, (e) => {
      e.preventDefault();
      $("otaDrop").classList.remove("drag");
    }),
  );
  $("otaDrop").addEventListener("drop", (e) => uploadFirmware(e.dataTransfer.files[0]));

  function exportConfiguration() {
    const a = document.createElement("a");
    a.href = "/api/config/export?t=" + Date.now();
    a.download = "touchdeck-config-" + new Date().toISOString().slice(0, 10) + ".json";
    document.body.appendChild(a);
    a.click();
    a.remove();
    showToast("Configuration backup download started", false);
  }
  async function importConfiguration(file) {
    if (!file) return;
    if (file.size > 98304) {
      showToast("The configuration backup is too large", true);
      $("backupFile").value = "";
      return;
    }
    try {
      const raw = await file.text();
      let parsed;
      try {
        parsed = JSON.parse(raw);
      } catch (e) {
        throw new Error("The selected file is not valid JSON");
      }
      if (!parsed || parsed.format !== "touchdeck-config")
        throw new Error("This is not a TouchDeck configuration backup");
      if (!confirm("Restore this configuration and restart the device? WiFi credentials will be preserved.")) return;
      $("backupImport").disabled = true;
      const data = await getJson("/api/config/import", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: raw,
      });
      showToast(data.message || "Configuration restored", false);
      $("backupImport").textContent = "Restarting...";
    } catch (e) {
      showToast(e.message, true);
      $("backupImport").disabled = false;
    } finally {
      $("backupFile").value = "";
    }
  }
  $("backupExport").addEventListener("click", exportConfiguration);
  $("backupImport").addEventListener("click", () => $("backupFile").click());
  $("backupFile").addEventListener("change", () => importConfiguration($("backupFile").files[0]));

  function updateFactoryReset() {
    const ready = $("factoryConfirm").value.trim() === "RESET";
    $("factoryReset").disabled = !ready;
  }
  $("factoryConfirm").addEventListener("input", updateFactoryReset);
  $("sdCard").addEventListener("change", () => {
    $("sdSave").disabled = $("sdCard").checked === !!config.display.sdCard;
  });
  $("sdSave").addEventListener("click", async () => {
    try {
      $("sdSave").disabled = true;
      const body = new URLSearchParams($("sdCard").checked ? { sdCard: "1" } : {});
      const data = await getJson("/save/sd", { method: "POST", body });
      showToast(data.message || "Saved", false);
      if (data.restarting) {
        $("sdSave").textContent = "Restarting...";
        setTimeout(() => location.reload(), 5000);
      }
    } catch (e) {
      showToast(e.message, true);
      $("sdSave").disabled = false;
    }
  });
  $("sdFormat").addEventListener("click", async () => {
    if (!confirm("Erase everything on the microSD card (pictures, brand icons) and create a new FAT file system?"))
      return;
    try {
      $("sdFormat").disabled = true;
      const body = new URLSearchParams({ confirmation: "FORMAT" });
      const data = await getJson("/api/sd/format", { method: "POST", body });
      showToast(data.message || "Formatting", false);
      $("sdFormat").textContent = "Restarting...";
      setTimeout(() => location.reload(), 8000);
    } catch (e) {
      showToast(e.message, true);
      $("sdFormat").disabled = false;
    }
  });
  /* WiFi co-processor (boards with ESP-Hosted only). */
  function showCoproc(c) {
    $("coprocBox").classList.toggle("hidden", !c);
    if (!c) return;
    $("coprocFw").textContent = c.firmware;
    $("coprocWant").textContent = c.expected;
    const running = c.update === "running";
    $("coprocState").textContent = running
      ? "Updating... " + c.progress + " %"
      : c.update === "error"
        ? "Update failed: " + c.error
        : c.update === "done"
          ? "Updated, restarting..."
          : c.firmware === c.expected
            ? "Up to date."
            : "Does not match this build: update it.";
    $("coprocUpdate").classList.toggle("hidden", running || c.firmware === c.expected);
  }
  $("coprocUpdate").addEventListener("click", async () => {
    if (!confirm("Update the WiFi co-processor firmware? Keep the deck powered until it restarts.")) return;
    try {
      $("coprocUpdate").disabled = true;
      const data = await getJson("/api/coprocessor/update", { method: "POST" });
      showToast(data.message || "Update started", false);
    } catch (e) {
      showToast(e.message, true);
    } finally {
      $("coprocUpdate").disabled = false;
    }
  });
  $("factoryReset").addEventListener("click", async () => {
    if ($("factoryConfirm").value.trim() !== "RESET") return;
    if (!confirm("Erase all settings and WiFi credentials? The device will restart in setup mode.")) return;
    try {
      $("factoryReset").disabled = true;
      $("factoryConfirm").disabled = true;
      const body = new URLSearchParams({ confirmation: "RESET" });
      const data = await getJson("/api/factory-reset", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body,
      });
      showToast(data.message || "Factory reset complete", false);
      $("factoryReset").textContent = "Restarting...";
    } catch (e) {
      showToast(e.message, true);
      $("factoryConfirm").disabled = false;
      updateFactoryReset();
    }
  });

  /* Glass galleries: crop and upload sequentially to bound device memory use. */
  /* Help tips: long hints (or ones marked data-tip) fold behind a "?" next to
   their label, card title or check text. Hints with an id are filled by code,
   and hints with nothing to hang on stay as they are. */
  function tipButton(target) {
    const b = document.createElement("button");
    b.type = "button";
    b.className = "tip-btn";
    b.textContent = "?";
    b.setAttribute("aria-label", "More info");
    b.setAttribute("aria-expanded", "false");
    b.onclick = (e) => {
      e.preventDefault();
      e.stopPropagation();
      const open = target.classList.toggle("tip-open");
      b.setAttribute("aria-expanded", open ? "true" : "false");
    };
    return b;
  }
  function initHelpTips() {
    const fold = (el) =>
      !el.id && !el.closest("#dkSetup") && (el.hasAttribute("data-tip") || el.textContent.replace(/\s+/g, " ").trim().length >= 80);
    qa(".ct-hint").forEach((el) => {
      const host = el.closest(".check-text")?.querySelector("strong");
      if (!fold(el) || !host || host.querySelector(".tip-btn")) return;
      host.appendChild(tipButton(el));
      el.classList.add("tip");
    });
    qa("p.field-hint").forEach((el) => {
      const prev = el.previousElementSibling;
      const title = prev?.classList.contains("card-head") ? prev.querySelector(".card-title") : prev;
      const host = title?.classList.contains("card-title")
        ? title
        : el.closest(".field")?.querySelector(".field-label") ||
          (prev?.classList.contains("field") ? prev.querySelector(".field-label") : null);
      if (!fold(el) || !host || host.querySelector(".tip-btn")) return;
      host.appendChild(tipButton(el));
      el.classList.add("tip");
    });
  }
  const walls = {
    l: { files: [], selected: new Set(), loaded: 24 },
    p: { files: [], selected: new Set(), loaded: 24 },
  };
  let wallSource = 0,
    wallView = 0;
  function wallGallery() {
    return wallSource === 2 ? $("wallBrowse").value : wallSource === 1 ? "d" : wallSource === 3 ? "b" : "m";
  }
  function resetWalls() {
    wallView++;
    wallCache = Math.max(Date.now(), wallCache + 1);
    for (const o of ["l", "p"]) {
      walls[o].loaded = 24;
      walls[o].files = [];
      walls[o].selected.clear();
      wallRender(o);
    }
    wallStatus();
  }
  function setWallSource(source) {
    $("wallBrowseField").classList.toggle("hidden", source !== 2);
    if (wallSource === source) return;
    wallSource = source;
    resetWalls();
  }
  $("wallBrowse").onchange = (e) => {
    e.stopPropagation();
    resetWalls();
  };
  $("wallBrowse").oninput = (e) => e.stopPropagation();
  let wallBusy = false,
    wallRefreshing = false,
    wallCache = Date.now();
  async function wallApi(path, method = "GET", body) {
    const r = await fetch("/api/deck/" + path, { method, body, cache: "no-store" });
    const j = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(j.message || "HTTP " + r.status);
    return j;
  }
  function wallButtons() {
    $("wallBrowse").disabled = wallBusy;
    for (const o of ["l", "p"]) {
      const s = walls[o];
      $("wallMore_" + o).disabled = wallBusy || wallRefreshing;
      const art = wallGallery() === "b";
      $("wallPick_" + o).disabled = wallBusy || wallSource === 1 || art;
      $("wallHint_" + o).textContent = art
        ? "Built-in pictures. Pick one and press Show now, or let them change on their own."
        : (wallGallery() === "d"
            ? "Daily pictures, downloaded by the deck. Uploads go to My pictures."
            : "Add pictures or drop them here.") +
          ((s.current || "").startsWith("b/") ? " The built-in pictures are shown meanwhile." : "");
      $("wallShow_" + o).disabled = wallBusy || s.selected.size !== 1;
      $("wallDelete_" + o).disabled = wallBusy || !s.selected.size || art;
      $("wallAll_" + o).disabled = wallBusy || !s.files.length || art;
      qa("button", $("wallLegacy_" + o)).forEach((b) => (b.disabled = wallBusy));
    }
  }
  function wallRender(o) {
    const s = walls[o],
      grid = $("wallGrid_" + o);
    s.selected = new Set([...s.selected].filter((n) => s.files.some((f) => f.n === n)));
    // The status poll re-renders every 5 s: skip when nothing changed and reuse
    // the <img> nodes, or the one-request-at-a-time device restarts every thumbnail.
    const sig = [
      wallCache,
      s.current,
      s.pinned,
      s.free,
      s.legacy,
      s.count,
      ...s.files.map((f) => f.n),
      "|",
      ...s.selected,
    ].join(",");
    if (sig === s.sig) return;
    s.sig = sig;
    if (s.imgsFor !== wallCache) {
      s.imgs = new Map();
      s.imgsFor = wallCache;
    }
    grid.replaceChildren();
    for (const f of s.files) {
      const button = document.createElement("button");
      button.type = "button";
      button.className = "btn";
      const sel = s.selected.has(f.n);
      button.style.cssText =
        "position:relative;display:flex;flex-direction:column;gap:5px;padding:5px;white-space:normal;border-width:2px";
      button.setAttribute("aria-pressed", sel ? "true" : "false");
      button.title = f.t || f.n;
      let img = s.imgs.get(f.n);
      if (!img) {
        img = document.createElement("img");
        img.loading = "lazy";
        img.alt = f.t || f.n;
        img.src =
          "/api/deck/walls/file?o=" +
          o +
          "&gallery=" +
          wallGallery() +
          "&n=" +
          encodeURIComponent(f.n) +
          "&v=" +
          wallCache;
        img.style.cssText = "width:100%;height:80px;object-fit:cover;border-radius:4px";
        s.imgs.set(f.n, img);
      }
      const label = document.createElement("span");
      label.style.cssText = "font-size:11px;min-height:14px;color:var(--accent)";
      label.textContent = [f.t || "", s.current === f.n ? "Current" : "", s.pinned === f.n ? "Pinned" : ""]
        .filter(Boolean)
        .join(" - ");
      button.style.borderColor = sel ? "var(--accent)" : "";
      const mark = document.createElement("span");
      mark.textContent = sel ? "\u2713" : "";
      mark.style.cssText =
        "position:absolute;top:9px;right:9px;width:20px;height:20px;border-radius:50%;display:" +
        (sel ? "flex" : "none") +
        ";align-items:center;justify-content:center;font-size:13px;background:var(--accent);color:#fff";
      button.append(img, label, mark);
      button.onclick = () => {
        if (wallBusy) return;
        if (s.selected.has(f.n)) s.selected.delete(f.n);
        else s.selected.add(f.n);
        wallRender(o);
      };
      grid.appendChild(button);
    }
    $("wallSpace_" + o).textContent =
      wallGallery() === "b"
        ? s.files.length + " pictures"
        : (wallSource === 2 ? (wallGallery() === "d" ? "Daily: " : "My pictures: ") : "") +
          s.files.length +
          " of " +
          (s.count || 0) +
          " pictures - about " +
          Math.max(0, Math.floor(((s.free || 0) - 256 * 1024) / (60 * 1024))) +
          " more pictures fit";
    $("wallMore_" + o).classList.toggle("hidden", s.files.length >= (s.count || 0));
    pfxSync();
    $("wallMore_" + o).disabled = wallBusy || wallRefreshing;
    const legacy = $("wallLegacy_" + o);
    legacy.replaceChildren();
    if (s.legacy) {
      legacy.append(document.createTextNode("Old single picture in use - "));
      const remove = document.createElement("button");
      remove.type = "button";
      remove.className = "btn";
      remove.textContent = "Remove";
      remove.onclick = () => wallAction(o, "wallpaper/remove?o=" + o);
      legacy.appendChild(remove);
    }
    wallButtons();
  }
  async function wallStatus() {
    if (wallRefreshing) return;
    wallRefreshing = true;
    const view = wallView,
      gallery = wallGallery();
    try {
      for (const o of ["l", "p"]) {
        const s = walls[o];
        let data,
          files = [];
        for (let offset = 0; offset < s.loaded; offset += 24) {
          data = await wallApi("walls?o=" + o + "&gallery=" + gallery + "&offset=" + offset + "&limit=24");
          if (view !== wallView) return;
          files.push(...data.files);
          if (offset + 24 >= data.count) break;
        }
        Object.assign(s, data, { files });
        const sd = data.sd;
        $("sdWallState").innerHTML = !sd.enabled
          ? 'Pictures are stored internally. To use a microSD card, enable it in <a href="#" data-page="maintenance">Maintenance &gt; microSD card</a>.'
          : !sd.mounted
            ? 'microSD card not mounted, using internal storage. See <a href="#" data-page="maintenance">Maintenance &gt; microSD card</a>.'
            : "Stored on the microSD card.";
        $("sdFormat").classList.toggle("hidden", !sd.enabled);
        $("sdState").textContent =
          (sd.format ? "Format at the last restart: " + sd.format + "\n" : "") +
          (!sd.enabled
            ? "Not enabled"
            : !sd.mounted
              ? "Card not mounted" +
                (sd.error ? " (" + sd.error + ")" : "") +
                " - using internal storage. " +
                (/not accepted/.test(sd.error || "")
                  ? "Format card below erases it and makes it readable."
                  : "Power the deck off and on to retry.") +
                (sd.log ? "\n" + sd.log : "")
              : "Mounted" +
                (sd.mode ? " (" + sd.mode + ")" : "") +
                ": " +
                Math.floor(data.free / 1048576) +
                " MB free of " +
                Math.floor(data.total / 1048576) +
                " MB - My pictures: " +
                sd.own.join(" landscape / ") +
                " portrait; Daily: " +
                sd.daily.join(" landscape / ") +
                " portrait");
        wallRender(o);
      }
    } catch (e) {
      showToast(e.message, true);
    } finally {
      wallRefreshing = false;
      for (const o of ["l", "p"]) $("wallMore_" + o).disabled = wallBusy;
      if (view !== wallView) wallStatus();
    }
  }
  // bust: after deletes, as names are reused once the newest files are gone.
  async function wallAction(o, path, bust = true) {
    if (wallBusy) return;
    wallBusy = true;
    wallButtons();
    try {
      await wallApi(path + "&gallery=" + wallGallery(), "POST");
      if (bust) {
        wallCache = Date.now();
        if (window.snOwnChanged) window.snOwnChanged();
      }
      await wallStatus();
    } catch (e) {
      showToast(e.message, true);
    } finally {
      wallBusy = false;
      wallButtons();
    }
  }
  async function wallJpeg(file, o) {
    const img = await createImageBitmap(file);
    try {
      const c = document.createElement("canvas");
      /* The device's screen (older firmware: the 3.5" deck). */
      const s = (config && config.screen) || { w: 480, h: 320 };
      c.width = o === "l" ? s.w : s.h;
      c.height = o === "l" ? s.h : s.w;
      const scale = Math.max(c.width / img.width, c.height / img.height),
        w = img.width * scale,
        h = img.height * scale;
      const ctx = c.getContext("2d");
      ctx.imageSmoothingEnabled = true;
      ctx.imageSmoothingQuality = "high";
      ctx.drawImage(img, (c.width - w) / 2, (c.height - h) / 2, w, h);
      const blob = await new Promise((resolve, reject) =>
        c.toBlob((blob) => (blob ? resolve(blob) : reject(new Error("JPEG conversion failed"))), "image/jpeg", 0.9),
      );
      const fx = await pfxFromFile(file);
      if (!fx) return blob;
      const at = (v, from, off, to) => Math.round((((v / 100) * from * scale + off) / to) * 1000) / 10;
      const pts = (fx.glow || "")
        .split(";")
        .map((p) => p.split(",").map(Number))
        .filter((p) => p.length === 3 && p.every(Number.isFinite))
        .map(([x, y, r]) =>
          [
            at(x, img.width, (c.width - w) / 2, c.width),
            at(y, img.height, (c.height - h) / 2, c.height),
            Math.min(8, at(r, img.width, 0, c.width)),
          ].join(","),
        ); /* the deck skips a radius over 8 */
      /* The deck keeps 63 characters: drop whole points rather than cut one. */
      while (pts.join(";").length > 63) pts.pop();
      fx.glow = pts.join(";");
      const bytes = new Uint8Array(await blob.arrayBuffer());
      return new Blob([bytes.subarray(0, 2), pfxSegment(fx), bytes.subarray(2)], { type: "image/jpeg" });
    } finally {
      img.close();
    }
  }
  /* Photo effects in a JPEG: APP10 "TDFX\0" + JSON, first in the file (see deck_wall_fx.cpp). */
  const PFX_SIG = [84, 68, 70, 88, 0];
  async function pfxFromFile(file) {
    const b = new Uint8Array(await file.slice(0, 65536).arrayBuffer());
    if (b[0] !== 0xff || b[1] !== 0xd8) return null;
    for (let at = 2; at + 4 <= b.length && b[at] === 0xff && b[at + 1] !== 0xda && b[at + 1] !== 0xd9;) {
      const len = (b[at + 2] << 8) | b[at + 3];
      if (len < 2) break;
      if (b[at + 1] === 0xea && PFX_SIG.every((v, i) => b[at + 4 + i] === v)) {
        try {
          const j = JSON.parse(new TextDecoder().decode(b.subarray(at + 4 + PFX_SIG.length, at + 2 + len)));
          if (!j || typeof j !== "object") return null;
          return { ...j, fx: (j.fx | 0) & 31, glow: String(j.glow || "") };
        } catch {
          return null;
        }
      }
      at += 2 + len;
    }
    return null;
  }
  function pfxSegment(fx) {
    /* The deck reads at most 512 bytes (TDFX signature + JSON): keys it does not know go first. */
    let js = new TextEncoder().encode(JSON.stringify({ ...fx, v: 1 }));
    if (js.length > 507) {
      const { fx: layers, glow, col, amt, spd } = fx;
      js = new TextEncoder().encode(JSON.stringify({ v: 1, fx: layers, glow, col, amt, spd }));
    }
    if (js.length > 507) throw new Error("photo effects too large to keep");
    const len = 2 + PFX_SIG.length + js.length;
    return new Uint8Array([0xff, 0xea, len >> 8, len & 255, ...PFX_SIG, ...js]);
  }
  /* The effects card edits the one selected picture, else the own picture on screen. It shows only
   for a picture that carries effects, or always with ?fx in the address (to give a picture effects). */
  const PFX_IDS = ["pfxGlow", "pfxSparks", "pfxEmbers", "pfxSmoke", "pfxGlitch"],
    PFX_COL = ["78c8ff", "ff28c8", "6ebeff", "285fd2"],
    pfxAuthor = new URLSearchParams(location.search).has("fx");
  let pfxKey = null,
    pfxPick = null,
    pfxLoaded = null; /* the target whose settings fill the card; Save waits for it */
  function pfxTarget() {
    for (const o of ["l", "p"]) if (walls[o].selected.size === 1) return { o, n: [...walls[o].selected][0] };
    /* Same rule as the deck editor: an odd rotation is landscape. */
    const o = config && config.display && config.display.rotation % 2 === 0 ? "p" : "l",
      cur = walls[o].current || "";
    return cur && !cur.startsWith("b/") && walls[o].files.some((f) => f.n === cur) ? { o, n: cur } : null;
  }
  function pfxQuery(t) {
    return "walls/fx?o=" + t.o + "&gallery=" + wallGallery() + "&n=" + encodeURIComponent(t.n);
  }
  function pfxRange(id, v) {
    setVal(id, v);
    $(id + "Val").textContent = $(id).value + "%";
  }
  function pfxFill(j) {
    PFX_IDS.forEach((id, i) => {
      setCheck(id, (j.fx >> i) & 1);
      pfxRange("pfxAmt" + i, (j.amt && j.amt[i]) || 100);
      pfxRange("pfxSpd" + i, (j.spd && j.spd[i]) || 100);
    });
    PFX_COL.forEach((c, i) => setVal("pfxCol" + i, "#" + ((j.col && j.col[i]) || c)));
    setVal("photoGlow", j.glow || "");
  }
  function pfxRead() {
    const j = {
      fx: PFX_IDS.reduce((m, id, i) => m | ($(id).checked ? 1 << i : 0), 0),
      glow: $("photoGlow").value.trim(),
      col: PFX_COL.map((c, i) =>
        $("pfxCol" + i)
          .value.replace("#", "")
          .toLowerCase(),
      ),
      amt: PFX_IDS.map((id, i) => Number($("pfxAmt" + i).value)),
      spd: PFX_IDS.map((id, i) => Number($("pfxSpd" + i).value)),
    };
    return j;
  }
  PFX_IDS.forEach((id, i) =>
    ["pfxAmt", "pfxSpd"].forEach((k) =>
      $(k + i).addEventListener("input", () => ($(k + i + "Val").textContent = $(k + i).value + "%")),
    ),
  );
  $("pfxDefaults").onclick = () => pfxFill({ fx: pfxRead().fx, glow: $("photoGlow").value });
  async function pfxSync() {
    const t = wallGallery() === "b" ? null : pfxTarget(),
      key = t ? t.o + wallGallery() + t.n : "";
    if (key === pfxKey) return;
    pfxKey = key;
    pfxPick = t;
    pfxLoaded = null;
    $("pfxCard").classList.toggle("hidden", !pfxAuthor);
    $("pfxSave").disabled = true;
    $("pfxDownload").classList.toggle("hidden", !t);
    if (!t) {
      $("pfxTarget").textContent = "Select one of your pictures in the gallery to give it effects.";
      return;
    }
    $("pfxDownload").href =
      "/api/deck/walls/file?o=" + t.o + "&gallery=" + wallGallery() + "&n=" + encodeURIComponent(t.n);
    $("pfxDownload").download = t.n;
    $("pfxTarget").textContent = "Picture: " + t.n;
    try {
      const j = await wallApi(pfxQuery(t));
      if (pfxPick !== t) return;
      pfxFill(j);
      pfxLoaded = t;
      $("pfxSave").disabled = false;
      $("pfxCard").classList.toggle("hidden", !pfxAuthor && !j.fx);
      $("pfxTarget").textContent = "Picture: " + t.n + (j.fx ? "" : " - no effects yet");
    } catch (e) {
      if (pfxPick !== t) return;
      pfxKey = null; /* the next refresh tries again */
      $("pfxTarget").textContent = "Picture: " + t.n + " - " + e.message;
    }
  }
  $("pfxSave").onclick = async () => {
    const t = pfxPick;
    if (!t || pfxLoaded !== t) return;
    const j = pfxRead();
    $("pfxSave").disabled = true;
    try {
      await wallApi(pfxQuery(t) + "&cfg=" + encodeURIComponent(JSON.stringify(j)), "POST");
      showToast(j.fx ? "Effects saved in " + t.n : "Effects removed from " + t.n);
      if (pfxPick === t) $("pfxTarget").textContent = "Picture: " + t.n + (j.fx ? "" : " - no effects yet");
    } catch (e) {
      showToast(e.message, true);
    } finally {
      $("pfxSave").disabled = !pfxPick || pfxLoaded !== pfxPick;
    }
  };
  window.snWallJpeg = wallJpeg; /* deck.js: a slideshow's upload */
  async function wallBatch(o, files) {
    if (wallBusy || !files.length) return;
    wallBusy = true;
    wallButtons();
    $("wallErrors_" + o).replaceChildren();
    let stored = 0,
      attempted = 0;
    try {
      for (let i = 0; i < files.length; i++) {
        attempted = i + 1;
        $("wallProgress_" + o).textContent = i + 1 + " / " + files.length;
        try {
          const blob = await wallJpeg(files[i], o),
            form = new FormData();
          form.append("wall", blob, "wall.jpg");
          await wallApi("walls?o=" + o + "&i=" + (i + 1) + "&c=" + files.length, "POST", form);
          stored++;
        } catch (e) {
          const line = document.createElement("div");
          line.textContent = files[i].name + ": " + e.message;
          $("wallErrors_" + o).appendChild(line);
          if (e.message === "flash full") break;
        }
      }
    } finally {
      if (window.snOwnChanged) window.snOwnChanged();
      $("wallProgress_" + o).textContent = attempted + " / " + files.length + " - " + stored + " stored";
      wallCache = Date.now();
      // Uploads land in My pictures: show them when Both was browsing Daily.
      if (wallSource === 2 && stored && $("wallBrowse").value !== "m") {
        $("wallBrowse").value = "m";
        resetWalls();
      } else await wallStatus();
      wallBusy = false;
      wallButtons();
    }
  }
  for (const o of ["l", "p"]) {
    $("wallMore_" + o).onclick = () => {
      if (wallBusy || wallRefreshing) return;
      walls[o].loaded += 24;
      wallStatus();
    };
    $("wallPick_" + o).onclick = () => $("wallFile_" + o).click();
    $("wallFile_" + o).oninput = (e) => e.stopPropagation();
    $("wallFile_" + o).onchange = (e) => {
      e.stopPropagation();
      const files = [...e.target.files];
      e.target.value = "";
      wallBatch(o, files);
    };
    const gallery = $("wallGallery_" + o);
    gallery.ondragover = (e) => {
      e.preventDefault();
      e.dataTransfer.dropEffect = wallBusy || wallSource === 1 || wallSource === 3 ? "none" : "copy";
    };
    gallery.ondrop = (e) => {
      e.preventDefault();
      if (wallSource !== 1 && wallSource !== 3) wallBatch(o, [...e.dataTransfer.files]);
    };
    $("wallShow_" + o).onclick = () =>
      wallAction(o, "walls/show?o=" + o + "&n=" + encodeURIComponent([...walls[o].selected][0]), false);
    $("wallDelete_" + o).onclick = () => {
      const n = walls[o].selected.size;
      if (!confirm("Delete " + n + (n === 1 ? " picture?" : " pictures?"))) return;
      wallAction(o, "walls/delete?o=" + o + "&n=" + encodeURIComponent([...walls[o].selected].join(",")));
    };
    $("wallAll_" + o).onclick = () => {
      if (confirm("Delete all " + (o === "l" ? "landscape" : "portrait") + " pictures?"))
        wallAction(o, "walls/delete?o=" + o + "&n=*");
    };
  }
  /* Daily pictures: status line, Download now, gallery refresh when the source or set changes. */
  let dailyActive = false,
    dailyRunning = false,
    dailyTick = 0;
  function dailyText(d) {
    if (d.running) return d.step + " - " + (d.got[0] + d.got[1]) + " of " + (d.want[0] + d.want[1]) + " stored";
    const parts = [d.files[0] + " landscape and " + d.files[1] + " portrait pictures on the device"];
    parts.push(d.lastRun ? "last download " + new Date(d.lastRun * 1000).toLocaleString() : "not downloaded yet");
    if (d.error) parts.push(d.error);
    return parts.join(" - ");
  }
  async function dailyStatus() {
    try {
      const d = await wallApi("daily");
      const refresh = dailyActive !== d.active || (dailyRunning && !d.running);
      dailyActive = d.active;
      setWallSource(d.source ?? (d.active ? 1 : 0));
      dailyRunning = d.running;
      $("dailyState").textContent = dailyText(d);
      $("dailyFetch").disabled = d.running;
      if (refresh) {
        wallCache = Date.now();
        await wallStatus();
      }
      wallButtons();
    } catch (e) {}
  }
  $("dailyFetch").onclick = async () => {
    try {
      showToast((await wallApi("daily/run", "POST")).message, false);
      await dailyStatus();
    } catch (e) {
      showToast(e.message, true);
    }
  };
  wallStatus();
  setInterval(() => {
    if (!document.hidden && !wallBusy && $("wallGrid_l").offsetParent !== null) wallStatus();
  }, 5000);
  setInterval(() => {
    if (document.hidden || $("wallGrid_l").offsetParent === null) return;
    if (dailyRunning || ++dailyTick % 5 === 0) dailyStatus();
  }, 2000);

  let initial = "deck";
  try {
    initial = localStorage.getItem("sn_page") || "deck";
  } catch (e) {}
  if (!document.querySelector('[data-nav="' + initial + '"]')) initial = "deck";
  try {
    $("srMore").open = localStorage.getItem("sn_diag") === "1";
  } catch (e) {}
  $("srMore").addEventListener("toggle", () => {
    try {
      localStorage.setItem("sn_diag", $("srMore").open ? "1" : "0");
    } catch (e) {}
  });
  initHelpTips();
  // The deck editor (deck.js) re-renders on every edit; fold before the paint, else the page jumps for a frame.
  window.snFoldTips = initHelpTips;
  window.snReload = loadConfig;
  window.snFormDirty = () => dirty;
  $("setupAgain").addEventListener("click", async () => {
    if (dirty && (!confirm("Discard unsaved changes on this page?") || !(await loadConfig()))) return;
    dirty = false;
    updateSaveBar();
    if (window.dkSetupOpen) window.dkSetupOpen();
  });
  new MutationObserver(initHelpTips).observe(document.body, { childList: true, subtree: true });
  showPage(initial);
  loadConfig();
  pollStatus();
})();
