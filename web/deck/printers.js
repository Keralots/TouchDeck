// Bambu printers: the Printers page, printer tiles and the printer pages built from them.
/* Bambu printers: deck.printers is saved with the deck; serial and code go
 straight to the device and are never read back. */
/* "temp" is a portal group: the tile stores nozzle / bed / chamber (PTEMP). */
const PSHOW = [
  ["hero", "Progress"],
  ["temp", "Temperature"],
  ["fan", "Fan"],
  ["filament", "Filament"],
  ["layer", "Layer"],
  ["light", "Light"],
  ["ams", "AMS unit"],
  ["ams_climate", "AMS climate"],
  ["slots", "All slots"],
  ["summary", "Summary"],
  ["ring", "Progress ring"],
];
const PTEMP = [
  ["nozzle", "Nozzle (right / only)"],
  ["nozzle_left", "Left nozzle"],
  ["nozzle_auto", "Active nozzle"],
  ["bed", "Bed"],
  ["chamber", "Chamber"],
];
const isTempShow = (s) => s === "nozzle" || s === "bed" || s === "chamber";
const prnTemp = (t) =>
  t.show === "nozzle" && (t.nozzle === "left" || t.nozzle === "auto") ? "nozzle_" + t.nozzle : t.show;
const PFAN = [
  ["part", "Part"],
  ["aux", "Aux (left)"],
  ["chamber", "Chamber"],
  ["heatbreak", "Heatbreak"],
  ["exhaust", "Exhaust (LAN)"],
  ["aux_right", "Right aux (LAN)"],
];
const PVIEW = [
  ["humidity", "Humidity"],
  ["temp", "Temperature"],
  ["drying", "Drying"],
];
let prnStat = {};
let haPrn = null; /* printers in HA's Bambu Lab integration, null = not asked yet */
let haPrnErr = "";
/* Default device names are "<model>_<serial>": show the model, plus the serial's end when two match. */
function haPrnLabel(p, list) {
  if (!p.model || p.name !== p.model + "_" + p.serial) return p.name;
  return list.filter((q) => q.model === p.model).length > 1 ? p.model + " " + p.serial.slice(-4) : p.model;
}
async function loadHaPrinters() {
  haPrn = [];
  haPrnErr = "Looking in Home Assistant...";
  renderPrinters();
  try {
    haPrn = (await api("/api/printers/ha")).printers || [];
    haPrnErr = haPrn.length ? "" : "No Bambu Lab printers in Home Assistant";
  } catch (e) {
    haPrnErr = e.message;
  }
  renderPrinters();
}
const prnName = (id) => {
  const d = (deck.printers || []).find((x) => x.id === id);
  return d ? d.name || d.id : id;
};
function prnTileName(t) {
  const s = isTempShow(t.show)
    ? PTEMP.find((x) => x[0] === prnTemp(t))
    : PSHOW.find((x) => x[0] === (t.show || "hero"));
  const fan = t.show === "fan" ? PFAN.find((x) => x[0] === (t.fan || "part")) : null;
  const view = t.show === "ams_climate" ? PVIEW.find((x) => x[0] === (t.view || "humidity")) : null;
  return (
    prnName(t.printer) +
    " " +
    (s ? s[1] : "") +
    (fan ? " " + fan[1] : "") +
    (view ? " " + (t.unit === 0 ? "Auto" : t.unit || 1) + " " + view[1] : "")
  );
}
function printerRow(t, i) {
  const ps = deck.printers || [];
  return (
    '<div class="dk-tile"><div class="dk-ic" style="background:#F5B83D">3D</div><div class="dk-tmain"><b>Printer</b><div class="dk-row" style="margin-top:4px"><select data-pt="' +
    i +
    '">' +
    ps.map((d) => opt(d.id, d.name || d.id, d.id === t.printer)).join("") +
    '</select><select data-psh="' +
    i +
    '">' +
    PSHOW.map(([v, l]) => opt(v, l, (isTempShow(t.show) ? "temp" : t.show || "hero") === v)).join("") +
    "</select>" +
    (isTempShow(t.show)
      ? '<select data-ptemp="' + i + '">' + PTEMP.map(([v, l]) => opt(v, l, prnTemp(t) === v)).join("") + "</select>"
      : "") +
    (t.show === "ams" || t.show === "ams_climate"
      ? '<select data-pau="' +
        i +
        '"' +
        (t.show === "ams_climate"
          ? ' title="Auto shows the unit that is drying (several take turns every minute), else the most humid one."'
          : "") +
        ">" +
        (t.show === "ams_climate" ? opt(0, "Auto", t.unit === 0) : "") +
        [1, 2, 3, 4, 5, 6].map((n) => opt(n, "Unit " + n, (t.unit ?? 1) === n)).join("") +
        "</select>"
      : "") +
    (t.show === "ams_climate"
      ? '<select data-pav="' +
        i +
        '">' +
        PVIEW.map(([v, l]) => opt(v, l, (t.view || "humidity") === v)).join("") +
        "</select>"
      : "") +
    (t.show === "fan"
      ? '<select data-pfan="' +
        i +
        '" title="Exhaust and right aux come from printers over LAN only (H2C, X2D, H3C); Home Assistant does not report them.">' +
        PFAN.map(([v, l]) => opt(v, l, (t.fan || "part") === v)).join("") +
        "</select>"
      : "") +
    "</div></div>" +
    '<div class="dk-tact">' +
    sizeSel(t, i) +
    "</div>" +
    '<div class="dk-more">' +
    (t.show === "ams_climate" && t.view !== "drying"
      ? '<label class="check-row standalone" title="While the unit dries, the tile shows the drying time left and its progress instead."><input type="checkbox" data-pdry="' +
        i +
        '"' +
        (t.drying !== false ? " checked" : "") +
        '><span class="check-box"></span><span class="check-text"><strong>Show drying while it dries</strong></span></label>'
      : "") +
    grp("Colours", (t.show === "ring" ? ringRow(t, i, "#4ADE80") : "") + lookOff(t, i), true) +
    whenField(t, i) +
    "</div>" +
    "</div>"
  );
}
function prnLine(d, s) {
  if (d.source === "ha" && !d.serial) return "Pick the printer in Home Assistant";
  if (!s.secret) return "Serial and access code not saved";
  if (!s.powered) return d.plug ? "Off (plug off)" : "Off";
  if (s.link === "absent") return "Off, or not on this network";
  return (
    (s.link || "") +
    (s.err ? " - " + s.err : "") +
    (s.state ? " - " + s.state.toLowerCase() : "") +
    (s.state === "RUNNING" ? " " + s.progress + "%" : "")
  );
}
/* Setup guide for a printer with no page or tile yet: details, connection, then its page. */
const prnUsed = (id) =>
  deck.pages.some((p) => p.printerPage === id || p.tiles.some((t) => t.type === "printer" && t.printer === id));
/* How each printer connects as the device has it; its status is about that, not unsaved edits. */
let prnSaved = {};
const prnKey = (d) => [d.source || "lan", d.ip || "", d.serial || ""].join("|");
function notePrnSaved(ps) {
  prnSaved = {};
  (ps || []).forEach((d) => (prnSaved[d.id] = prnKey(d)));
}
function prnGuide(d, s) {
  if (prnUsed(d.id)) return 0;
  const ha = d.source === "ha",
    sec = prnSec.get(d) || {};
  let n, t;
  if (!prnStat[d.id] || !s.secret || prnSaved[d.id] !== prnKey(d)) {
    n = 1;
    t = (ha ? d.serial : d.ip && (s.secret || (sec.s && sec.c)))
      ? 'Press "Save printer settings" at the bottom of the page to connect it.'
      : ha
        ? "Pick the printer in Home Assistant."
        : "Enter its IP address, serial and access code.";
  } else if (s.link !== "online" || !s.state) {
    n = 2;
    t = !s.powered
      ? "The printer is off: it connects once " + (d.plug ? "its plug is on." : "it is powered.")
      : s.link === "absent"
        ? "Nothing answers at its IP address: switch the printer on, or check the address."
      : s.link === "failed"
        ? "No connection" +
          (s.err ? " (" + s.err + ")" : "") +
          (ha ? ". Check the printer in Home Assistant." : ". Check the IP address, serial and access code.")
        : "Waiting for the printer to report...";
  } else {
    n = 3;
    t = "Online. Create its page to show it on the deck.";
  }
  return {
    n: n,
    html:
      '<div class="note wide" style="margin:0"><span class="note-k">Step ' +
      n +
      " of 3</span><span>" +
      esc(t) +
      "</span></div>",
  };
}
async function printersStatus() {
  if (!prnOn()) return;
  try {
    const r = await api("/api/printers");
    prnStat = {};
    (r.printers || []).forEach((s) => (prnStat[s.id] = s));
    renderPrinters();
  } catch (e) {}
}
/* The card's tag: printer count and how many are online. */
function prnTag() {
  const ps = deck.printers || [];
  const on = ps.filter((d) => (prnStat[d.id] || {}).link === "online").length;
  $("dkPrnTag").textContent = ps.length
    ? ps.length + " printer" + (ps.length > 1 ? "s" : "") + ", " + on + " online"
    : "Bambu Lab";
}
function renderPrinters() {
  const el = $("dkPrn");
  if (!el) return;
  $("dkPrnCard").classList.toggle("hidden", !prnOn());
  const ps = deck.printers || [];
  prnTag();
  /* MAX_PRINTERS in deck_config.h: the device refuses a deck with more. */
  $("dkPrnAdd").disabled = ps.length >= 2;
  $("dkPrnAdd").title = ps.length >= 2 ? "Two printers at most" : "";
  if (
    ps.some(
      (d, i) =>
        document.activeElement &&
        document.activeElement.closest &&
        document.activeElement.closest('[data-prb="' + i + '"]'),
    )
  )
    return;
  el.innerHTML =
    ps
      .map((d, i) => {
        const s = prnStat[d.id] || {};
        const ha = d.source === "ha",
          g = prnGuide(d, s);
        if (ha && haPrn === null) setTimeout(loadHaPrinters);
        const haList = (haPrn || []).slice();
        if (d.serial && !haList.some((p) => p.serial === d.serial))
          haList.unshift({ serial: d.serial, name: d.serial, model: "" });
        return (
          '<div class="dk-more" data-prb="' +
          i +
          '" style="margin-bottom:10px">' +
          (g ? g.html : "") +
          '<div class="field"><label class="field-label">Source</label><select data-prsrc="' +
          i +
          '">' +
          opt("lan", "Printer LAN", !ha) +
          opt("ha", "Home Assistant", ha) +
          "</select></div>" +
          (ha
            ? '<div class="field"><label class="field-label">Printer in Home Assistant</label><div class="dk-row" style="flex-wrap:nowrap"><select style="flex:1;min-width:0" data-prha="' +
              i +
              '"><option value="">' +
              (haList.length ? "Pick a printer" : "None found") +
              "</option>" +
              haList.map((p) => opt(p.serial, haPrnLabel(p, haList), p.serial === d.serial)).join("") +
              '</select><button type="button" class="btn" data-prhf="1">Refresh</button></div>' +
              (haPrnErr ? '<p class="field-hint">' + esc(haPrnErr) + "</p>" : "") +
              "</div>"
            : "") +
          [
            ["id", "Id (letters, digits, _)", "h2c"],
            ["name", "Name", "H2C"],
            ...(ha ? [] : [["ip", "IP address", "192.168.0.54"]]),
            ["plug", "Plug (HA switch, optional)", "switch.printer_plug"],
            ["energy", "Energy meter (HA sensor, kWh, optional)", "sensor.printer_energy_total"],
          ]
            .map(
              ([k, l, ph]) =>
                '<div class="field" data-prf="' +
                k +
                '"><label class="field-label">' +
                l +
                '</label><input type="text" data-pr="' +
                i +
                '" data-prk="' +
                k +
                '" value="' +
                esc(d[k] || "") +
                '" placeholder="' +
                ph +
                '" spellcheck="false"></div>',
            )
            .join("") +
          (ha
            ? ""
            : '<div class="field"><label class="field-label">Serial</label><input type="text" data-prsec="' +
              i +
              '" data-prsk="s" placeholder="' +
              (s.secret ? "saved - leave empty to keep" : "printer serial number") +
              '" autocomplete="off" spellcheck="false"></div>' +
              '<div class="field"><label class="field-label">Access code</label><input type="password" data-prsec="' +
              i +
              '" data-prsk="c" placeholder="' +
              (s.secret ? "saved - leave empty to keep" : "LAN access code") +
              '" autocomplete="off"></div>') +
          '<div class="field wide"><div class="dk-row">' +
          '<button type="button" class="btn' +
          (g && g.n === 3 ? " btn-accent" : "") +
          '" data-prp="' +
          i +
          '">Create printer page</button><button type="button" class="btn btn-danger" data-prx="' +
          i +
          '">Remove</button></div><div class="dk-status"><span class="dk-dot ' +
          (s.link === "online" ? "ok" : s.link === "failed" ? "err" : s.powered && s.link !== "absent" ? "busy" : "") +
          '"></span><span>' +
          esc(prnLine(d, s)) +
          "</span></div></div></div>"
        );
      })
      .join("") || '<p class="dk-empty">No printers yet.</p>';
  el.querySelectorAll("[data-pr]").forEach(
    (x) =>
      (x.onchange = () => {
        const d = ps[+x.dataset.pr],
          k = x.dataset.prk,
          v = x.value.trim();
        if (k === "id" && v !== d.id) {
          deck.pages.forEach((p) => {
            if (p.printerPage === d.id) p.printerPage = v;
            if (onPrn(p, d.id)) p.when.printer = v;
            p.tiles.forEach((t) => {
              if (onPrn(t, d.id)) t.when.printer = v;
              if (t.type === "printer" && t.printer === d.id) t.printer = v;
            });
          });
        }
        if (v || k === "id") d[k] = v;
        else delete d[k];
        edited();
      }),
  );
  el.querySelectorAll("[data-prsrc]").forEach(
    (x) =>
      (x.onchange = () => {
        const d = ps[+x.dataset.prsrc];
        if (x.value === "ha") d.source = "ha";
        else {
          delete d.source;
          delete d.serial;
        }
        setDirty(true);
        x.blur(); /* renderPrinters skips a block that has the focus */
        renderPrinters();
      }),
  );
  el.querySelectorAll("[data-prha]").forEach(
    (x) =>
      (x.onchange = () => {
        const d = ps[+x.dataset.prha],
          p = (haPrn || []).find((q) => q.serial === x.value);
        if (x.value) d.serial = x.value;
        else delete d.serial;
        if (p && p.model && (!d.name || /^Printer \d+$/.test(d.name))) d.name = p.model;
        setDirty(true);
        x.blur();
        renderPrinters();
        renderPage();
      }),
  );
  el.querySelectorAll("[data-prhf]").forEach(
    (b) =>
      (b.onclick = () => {
        b.blur();
        loadHaPrinters();
      }),
  );
  /* Typed serial and code live in prnSec: the status poll rebuilds this list every 3 s. */
  el.querySelectorAll("[data-prsec]").forEach((x) => {
    const d = ps[+x.dataset.prsec],
      k = x.dataset.prsk;
    x.value = (prnSec.get(d) || {})[k] || "";
    x.oninput = () => {
      const v = prnSec.get(d) || {};
      v[k] = x.value.trim();
      prnSec.set(d, v);
      if (window.snSaveBarUpdate) window.snSaveBarUpdate();
    };
  });
  el.querySelectorAll("[data-prp]").forEach(
    (b) =>
      (b.onclick = () => {
        const d = ps[+b.dataset.prp],
          s = prnStat[d.id] || {};
        // The page is built from the printer's report: nozzles, chamber and AMS units.
        if (s.link !== "online" || !s.state) {
          alert(
            (d.name || d.id) +
              " has not reported yet, so the page cannot know its nozzles, chamber and AMS units. Wait until it shows online with a state, then try again.",
          );
          return;
        }
        const add = printerPage(d, s);
        if (deck.pages.length + add.length > MAX_PAGES)
          return alert(
            "The deck holds at most " +
              MAX_PAGES +
              " pages and " +
              (d.name || d.id) +
              " needs " +
              add.length +
              (add.length > 1 ? " (with its AMS page)" : "") +
              ". Delete a page first.",
          );
        deck.pages.push(...add);
        cur = pages().length - add.length;
        setDirty(true);
        render();
      }),
  );
  el.querySelectorAll("[data-prx]").forEach(
    (b) =>
      (b.onclick = () => {
        const d = ps[+b.dataset.prx];
        if (!confirm("Remove " + (d.name || d.id) + " and its printer tiles?")) return;
        b.blur(); // the list is not redrawn under the focus
        deck.printers = ps.filter((x) => x !== d);
        if (!deck.printers.length) delete deck.printers;
        deck.pages.forEach((p) => {
          if (p.printerPage === d.id) delete p.printerPage;
          if (onPrn(p, d.id)) {
            delete p.when;
            delete p.auto;
          }
          /* "Any printer" goes with the last printer. */
          if (!deck.printers && onPrn(p, "*")) {
            delete p.when;
            delete p.auto;
          }
          p.tiles = p.tiles.filter((t) => !(t.type === "printer" && t.printer === d.id));
          p.tiles.forEach((t) => {
            if (onPrn(t, d.id) || (!deck.printers && onPrn(t, "*"))) delete t.when;
          });
        });
        setDirty(true);
        render();
      }),
  );
}
/* Progress and temperatures, with an AMS page stacked below. Tiles are placed in
   order on a 4-column landscape and a 2-column portrait grid. */
/* more: pages about to be added with this one. */
function printerPage(d, s, more = []) {
  const id = d.id,
    all = deck.pages.concat(more),
    u = (Date.now() + more.length).toString(36).slice(-4);
  const t = (show, w, ex, h) =>
    Object.assign(
      {
        id: show + ((ex && (ex.nozzle || ex.unit)) || "") + u,
        type: "printer",
        printer: id,
        show: show,
        pos: {},
        w: w,
        h: h || 1,
      },
      ex || {},
    );
  /* First free spot, row by row; returns the rows used. flat: every tile one row high. */
  const place = (tiles, ori, cols, flat) => {
    const used = [];
    const free = (x, y, w, h) => {
      for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) if (used[j] && used[j][i]) return false;
      return true;
    };
    let rows = 0;
    tiles.forEach((tl) => {
      const w = Math.min(tl.w, cols),
        h = flat ? 1 : tl.h;
      let x = 0,
        y = 0;
      for (; ; y++) {
        for (x = 0; x + w <= cols && !free(x, y, w, h); x++);
        if (x + w <= cols) break;
      }
      for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) (used[j] = used[j] || [])[i] = true;
      tl.pos[ori] = { x: x, y: y, w: w, h: h };
      rows = Math.max(rows, y + h);
    });
    return rows;
  };
  /* Past the board's grid the last tiles would be hidden: tall tiles go one row high. */
  const fit = (tiles, ori, cols) => {
    const rows = place(tiles, ori, cols);
    return rows > scr.gridMax ? place(tiles, ori, cols, true) : rows;
  };
  const page = (tiles) => {
    const rows = { landscape: fit(tiles, "landscape", 4), portrait: fit(tiles, "portrait", 2) };
    tiles.forEach((tl) => {
      delete tl.w;
      delete tl.h;
    });
    return { landscape: { cols: 4, rows: rows.landscape }, portrait: { cols: 2, rows: rows.portrait } };
  };
  const tiles = [t("hero", 4)];
  if (s.dual)
    tiles.push(
      t("nozzle", 1, { nozzle: "left" }),
      t("nozzle", 1),
      t("bed", 1),
      t("chamber", 1),
      t("filament", 2),
      t("layer", 1),
      t("light", 1),
    );
  else if (s.chamber)
    tiles.push(t("nozzle", 1), t("bed", 1), t("chamber", 1), t("layer", 1), t("filament", 3), t("light", 1));
  else tiles.push(t("nozzle", 1), t("bed", 1), t("layer", 1), t("light", 1), t("filament", 4));
  let pid = "prn_" + id,
    n = 2;
  while (all.some((p) => p.id === pid || p.id === pid + "_ams")) pid = "prn_" + id + "_" + n++;
  /* AMS HT 1x1, a four-slot AMS 2x1, the nine-slot AMS 3H 2x2. */
  const ams = [],
    count = Math.max(0, Math.min(6, Math.floor(+s.ams) || 0));
  for (let i = 0; i < count; i++) {
    const slots = (s.slots || [])[i] || 4;
    ams.push(t("ams", slots === 1 ? 1 : 2, { unit: i + 1 }, slots > 4 ? 2 : 1));
  }
  const own = () => ({ group: pid, printerPage: id, when: { printer: id, state: "on" } });
  return [{ id: pid, name: d.name || id, ...own(), layouts: page(tiles), tiles: tiles }].concat(
    count ? [{ id: pid + "_ams", name: (d.name || id) + " AMS", ...own(), layouts: page(ams), tiles: ams }] : [],
  );
}
/* Printer tile fields. */
function bindPrinterTiles(v) {
  const { el, p } = v;
  if ($("dkAddPrinter"))
    $("dkAddPrinter").onclick = () => {
      const t = {
        id: "pr" + Date.now().toString(36),
        type: "printer",
        printer: deck.printers[0].id,
        show: "hero",
      };
      setSize(t, "2x1");
      addTile(p, t);
      edited();
    };
  el.querySelectorAll("[data-pt]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.pt],
          w = t.when;
        if (w && typeof w === "object" && w.printer === t.printer) w.printer = x.value;
        t.printer = x.value;
        edited();
      }),
  );
  el.querySelectorAll("[data-psh]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.psh];
        if (x.value !== "temp") t.show = x.value;
        else if (!isTempShow(t.show)) t.show = "nozzle";
        if (t.show !== "nozzle") delete t.nozzle;
        if (x.value === "ams") t.unit = t.unit || 1;
        else if (x.value === "ams_climate") t.unit = t.unit ?? 1;
        else delete t.unit;
        if (x.value !== "fan") delete t.fan;
        if (x.value !== "ring") delete t.ringColor;
        if (x.value !== "ams_climate") {
          delete t.view;
          delete t.drying;
        }
        edited();
      }),
  );
  el.querySelectorAll("[data-ptemp]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.ptemp];
        t.show = x.value.startsWith("nozzle") ? "nozzle" : x.value;
        if (x.value === "nozzle_left") t.nozzle = "left";
        else if (x.value === "nozzle_auto") t.nozzle = "auto";
        else delete t.nozzle;
        edited();
      }),
  );
  el.querySelectorAll("[data-pau]").forEach(
    (x) =>
      (x.onchange = () => {
        p.tiles[+x.dataset.pau].unit = +x.value;
        edited();
      }),
  );
  el.querySelectorAll("[data-pfan]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.pfan];
        if (x.value === "part") delete t.fan;
        else t.fan = x.value;
        edited();
      }),
  );
  el.querySelectorAll("[data-pav]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.pav];
        if (x.value === "humidity") delete t.view;
        else t.view = x.value;
        if (x.value === "drying") delete t.drying;
        edited();
      }),
  );
  el.querySelectorAll("[data-pdry]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.pdry];
        if (x.checked) delete t.drying;
        else t.drying = false;
        edited();
      }),
  );
}
