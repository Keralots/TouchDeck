// Undo and redo. setDirty() reports every edit here; a step is the whole deck as JSON.
const UNDO_MAX = 60;
let undoPast = [],
  undoNext = [],
  undoNow = "" /* the deck after the last recorded edit */,
  undoSaved = "" /* the deck as stored on the device */,
  undoField = null /* typing in one field is one step */,
  undoPrn = [] /* the printer objects of undoNow */,
  undoUid = 0;
document.addEventListener("focusout", () => (undoField = null));
/* A step replaces the printer objects, and their ids can be edited: each printer has a number
 of its own, and its typed secrets are kept under that. */
const undoUids = new WeakMap(),
  undoSecs = new Map();
function undoUidOf(d) {
  if (!undoUids.has(d)) undoUids.set(d, ++undoUid);
  return undoUids.get(d);
}
function undoMark(json) {
  undoNow = json;
  undoPrn = (deck.printers || []).slice();
}
function undoStep() {
  undoPrn.forEach((d) => prnSec.get(d) && undoSecs.set(undoUidOf(d), prnSec.get(d)));
  return { json: undoNow, prn: undoPrn.map(undoUidOf) };
}
function undoReset() {
  undoPast = [];
  undoNext = [];
  undoField = null;
  undoSecs.clear();
  undoSaved = JSON.stringify(deck);
  undoMark(undoSaved);
  undoSync();
}
function undoNote() {
  const json = JSON.stringify(deck);
  if (json === undoNow) return;
  const e = window.event,
    field = e && e.type === "input" ? e.target : null;
  if (!field || field !== undoField) {
    undoPast.push(undoStep());
    if (undoPast.length > UNDO_MAX) undoPast.shift();
  }
  undoField = field;
  undoNext = [];
  undoMark(json);
}
/* json is on the device now. A setup step that failed to save took its own edit back: drop that step. */
function undoStored(json) {
  undoSaved = json;
  undoMark(JSON.stringify(deck));
  while (undoPast.length && undoPast[undoPast.length - 1].json === undoNow) undoPast.pop();
  undoSync();
}
function undoSync() {
  [
    ["dkUndo", undoPast],
    ["dkRedo", undoNext],
  ].forEach(([id, list]) => $(id) && ($(id).disabled = !list.length));
}
const undoIcon = (d) => '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="' + d + '"/></svg>';
const undoButtons = () =>
  '<button type="button" class="btn dk-sq" id="dkUndo" title="Undo (Ctrl+Z)" aria-label="Undo">' +
  undoIcon("M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3") +
  '</button><button type="button" class="btn dk-sq" id="dkRedo" title="Redo (Ctrl+Y)" aria-label="Redo">' +
  undoIcon("m15 14 5-5-5-5M20 9H10a6 6 0 0 0 0 12h3") +
  "</button>";
/* The page a step changed, the one on screen first. Null when only a page went away or none changed. */
function undoPage(was, id) {
  const old = new Map(was.pages.map((p) => [p.id, JSON.stringify(p)])),
    diff = pages().filter((p) => old.get(p.id) !== JSON.stringify(p));
  return diff.find((p) => p.id === id) || diff[0] || null;
}
function undoGo(from, to) {
  if (!deck || !from.length) return;
  const was = deck,
    at = pages()[cur],
    tile = at && at.tiles[sel],
    step = from.pop();
  to.push(undoStep());
  deck = JSON.parse(step.json);
  undoMark(step.json);
  undoField = null;
  undoPrn.forEach((d, i) => {
    const v = undoSecs.get(step.prn[i]);
    undoUids.set(d, step.prn[i]);
    if (v && (v.s || v.c)) prnSec.set(d, v);
  });
  const p = undoPage(was, at && at.id) || pages().find((x) => at && x.id === at.id);
  cur = p ? pages().indexOf(p) : Math.max(0, Math.min(cur, pages().length - 1));
  msel.clear();
  selectMode = false;
  gframe = null;
  deselect();
  /* The selected tile stays selected; a tile that came back is selected. */
  const old = p && was.pages.find((x) => x.id === p.id),
    back = old && p.tiles.filter((t) => !old.tiles.some((o) => o.id === t.id));
  if (p) {
    sel = p.id === at.id ? p.tiles.findIndex((t) => tile && tile.id && t.id === tile.id) : -1;
    if (sel < 0 && back && back.length === 1) sel = p.tiles.indexOf(back[0]);
    selPage = p;
  }
  deckRev++;
  showDirty(undoNow !== undoSaved || deckSaving > 0);
  /* renderPrinters() skips a printer whose field has the focus. */
  if (document.activeElement) document.activeElement.blur();
  render();
  pagesSync();
  if (JSON.stringify(was.printers) !== JSON.stringify(deck.printers) && visiblePage() === "deck")
    $("dkMsg").textContent = "The printer list on the Printers page changed";
}
const undo = () => undoGo(undoPast, undoNext),
  redo = () => undoGo(undoNext, undoPast);
const visiblePage = () => (document.querySelector(".page.active") || { dataset: {} }).dataset.page;
document.addEventListener("keydown", (e) => {
  const k = e.key.toLowerCase();
  if (!(e.ctrlKey || e.metaKey) || e.altKey || (k !== "z" && k !== "y")) return;
  if (!["deck", "printers"].includes(visiblePage()) || document.querySelector(".dk-modal.show")) return;
  /* Text fields keep the browser's own undo; not in the middle of a drag. */
  if (e.target.matches("textarea,input:not([type=checkbox]):not([type=range]):not([type=color])")) return;
  if (document.querySelector(".dk-gt.drag, .dk-ghost:not([hidden])")) return;
  e.preventDefault();
  if (k === "y" || e.shiftKey) redo();
  else undo();
});
