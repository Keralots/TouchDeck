// Core helpers: requests, escaping, the unsaved state and the page list. portal.js and the deck
// talk through window hooks: window.sn* are set by portal.js, window.dk* by the deck.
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
  if (v) {
    deckRev++;
    undoNote();
  } else undoStored(JSON.stringify(deck));
  showDirty(v);
}
function showDirty(v) {
  dirty = v;
  undoSync();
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
