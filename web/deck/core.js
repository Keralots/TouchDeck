async function api(p, o) {
  const r = await fetch(p, o);
  const t = await r.text();
  let j = null;
  try {
    j = JSON.parse(t);
  } catch (e) {}
  if (!r.ok) throw new Error((j && (j.message || j.error)) || t || "HTTP " + r.status);
  return j;
}
const esc = (s) =>
  String(s == null ? "" : s).replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const domainOf = (e) => {
  const i = (e || "").indexOf(".");
  return i > 0 ? e.slice(0, i) : "";
};
/* deckRev counts edits: a save clears dirty only if nothing changed while it was sent. */
let deckRev = 0;
function setDirty(v) {
  if (v) deckRev++;
  dirty = v;
  $("dkMsg").textContent = v ? "Unsaved changes" : "Saved";
  if (window.snSaveBarUpdate) window.snSaveBarUpdate();
}
/* After an edit in the editor: mark the deck unsaved and draw the page again. */
function edited() {
  setDirty(true);
  renderPage();
}
/* Printers off (General page, window.snPrn from portal.js): printer pages and
 tiles stay in deck.json but are left out here, as the firmware does. */
const prnOn = () => !!window.snPrn,
  offT = (t) => t.type === "printer" && !prnOn();
/* "when" tiles: k names the condition (a PC, or an entity and state), neg = shown while it is not met.
 pv holds the preview's answer per condition (default met); a tile it hides is laid out like an off one. */
let pv = {};
const whenOf = (t) => {
  const w = t.when;
  if (w === "pc-on" || w === "pc-off")
    return { k: "pc:" + ((isPcCmd(t) ? t.tap.pc : t.pc) || (pcs[0] || {}).id || ""), neg: w === "pc-off" };
  if (w === "sound-on" || w === "sound-off") return { k: "sound", neg: w === "sound-off" };
  if (w === "music-on" || w === "music-off") return { k: "music", neg: w === "music-off" };
  if (w && typeof w === "object" && w.printer !== undefined)
    return { k: "p:" + w.printer + (w.state === "printing" ? ":printing" : ""), neg: false };
  if (w && typeof w === "object") {
    const s = String(w.state || ""),
      n = s[0] === "!";
    return { k: "e:" + (w.entity || "") + "=" + (n ? s.slice(1) : s), neg: n };
  }
  return null;
};
const hidT = (t) => {
  if (offT(t)) return true;
  const c = whenOf(t);
  return !!c && (pv[c.k] !== false) === c.neg;
};
function whenBar(p) {
  const ks = [],
    here = new Set();
  pages().forEach((q) =>
    q.tiles.forEach((t) => {
      const c = whenOf(t);
      if (!c || offT(t)) return;
      if (!ks.includes(c.k)) ks.push(c.k);
      if (q === p) here.add(c.k);
    }),
  );
  if (!ks.length) return "";
  return (
    '<div class="dk-row" style="margin-bottom:12px"><span class="field-label" style="margin:0">Preview as if</span>' +
    ks
      .map((k) => {
        let nm;
        if (k.startsWith("pc:")) {
          const pc = pcs.find((x) => x.id === k.slice(3)) || (k === "pc:" && pcs[0]);
          nm = pc ? pc.name : "PC";
        } else if (k === "sound") nm = "PC sound";
        else if (k === "music") nm = "Music";
        else if (k.startsWith("p:")) {
          const [id, st] = k.slice(2).split(":"),
            pr = (deck.printers || []).find((x) => x.id === id);
          nm = (pr ? pr.name || pr.id : id) + (st ? " printing" : " on");
        } else nm = k.slice(2).replace("=", " is ");
        const on = pv[k] !== false,
          yes = k.startsWith("pc:") ? ["On", "Off"] : ["Yes", "No"];
        const off = here.has(k) ? "" : ' disabled title="No tile on this page depends on it"';
        return (
          '<span class="dk-pvg' +
          (off ? " off" : "") +
          '"><span class="dk-tsub" style="margin:0">' +
          esc(nm) +
          "</span>" +
          [
            [1, yes[0]],
            [0, yes[1]],
          ]
            .map(
              (o) =>
                '<button type="button" class="chip page-tab' +
                (on === !!o[0] ? " on" : "") +
                '"' +
                off +
                ' data-pv="' +
                esc(k) +
                '" data-pvv="' +
                o[0] +
                '">' +
                o[1] +
                "</button>",
            )
            .join("") +
          "</span>"
        );
      })
      .join("") +
    "</div>"
  );
}
function whenField(t, i) {
  const w = t.when,
    k = whenKind(w);
  const hint = !k
    ? ""
    : (k === "entity"
        ? "The state as Home Assistant reports it (on, off, home, playing...). Hidden until it is known."
        : k === "printer"
          ? "On = the printer is powered and reports. Prints = a job runs, and for the minutes after it ends (0 = only during the job)."
          : k.startsWith("sound")
            ? "Needs the companion's Audio visualizer switch. Sound counts after 2 s, silence after 30 s."
            : k.startsWith("music")
              ? "Music = the PC plays sound (companion Audio visualizer switch) or a Home Assistant player of a Now playing tile plays a stream (not one of its inputs). Silence counts after 30 s."
              : "The PC counts as off about a minute after its companion goes quiet.") +
      " Its cell is free otherwise: another tile with the opposite condition can take it. Switch the Preview above the grid to place it.";
  let h =
    '<div class="field">' +
    lbl("Show", hint) +
    '<select data-wh="' +
    i +
    '">' +
    whenOpts(k, { noPc: t.type === "printer" })
      .map((o) => opt(o[0], o[1], k === o[0]))
      .join("") +
    "</select></div>";
  if (k === "printer") h += prnWhenHtml(w, i);
  if (k === "entity") h += entWhenHtml(w, i);
  return grp("Visibility", h);
}
/* With printers off the deck builds no page shown with a printer, nor a printer's own page
 (at least half printer tiles): the editor leaves them out too. */
const ownPrnPage = (p) => {
  const n = p.tiles.filter((t) => t.type === "printer").length;
  return whenKind(p.when) === "printer" || (!!p.printerPage && n > 0 && 2 * n >= p.tiles.length);
};
const pages = () => deck.pages.filter((p) => p.type !== "metrics" && (prnOn() || !ownPrnPage(p)));
const MAX_PAGES = 8; // firmware MAX_DECK_PAGES, counts every page in deck.json
window.dkPrnSync = () => {
  if (deck) render();
};
/* The editor shows the layout of the deck's rotation (portal.js calls this when it loads the settings). */
window.dkOriSync = (rotation) => {
  const o = rotation % 2 ? "landscape" : "portrait";
  if (o === ori) return;
  ori = o;
  sel = -1;
  if (deck) render();
};
const visible = () => ["deck", "printers", "ha"].includes(document.querySelector(".page.active")?.dataset.page);
