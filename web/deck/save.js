// Saving and loading the deck, printer secrets, the Printers save bar and start-up.
/* The Sleep card's "After waking show" list (portal.js). */
const pagesSync = () =>
  window.snPagesSync &&
  window.snPagesSync(
    deck.pages.filter((p) => p.type !== "metrics").map((p, i) => ({ id: p.id || "page" + (i + 1), name: p.name })),
  );

/* save; the Printers page saves the same deck from its save bar */
let deckSaving = 0; /* sent, no answer yet: the device may hold either deck */
async function saveDeck() {
  const rev = deckRev,
    body = JSON.stringify(deck);
  deckSaving++;
  try {
    await api("/api/deck", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: body,
    });
    deckSaving--;
    notePrnSaved(JSON.parse(body).printers);
    photoDailySync();
    if (rev === deckRev) setDirty(false);
    else {
      undoSaved = body;
      showDirty(undoNow !== body);
    }
    pagesSync();
    return true;
  } catch (e) {
    deckSaving--;
    if (rev !== deckRev) showDirty(undoNow !== undoSaved);
    alert("Not saved: " + e.message);
    return false;
  }
}
/* Typed serial and code of LAN printers; empty fields keep what is stored. */
const typedSecrets = () =>
  (deck && deck.printers ? deck.printers : []).filter((d) => {
    const v = prnSec.get(d);
    return d.source !== "ha" && v && (v.s || v.c);
  });
/* Taken before the deck is sent, so each secret goes to the id that deck holds. */
const secretSnap = () =>
  typedSecrets().map((d) => {
    const v = prnSec.get(d);
    return { d: d, id: d.id, s: v.s || "", c: v.c || "" };
  });
async function storeSecrets(list) {
  for (const x of list) {
    const q = new URLSearchParams();
    q.set("id", x.id);
    q.set("serial", x.s);
    q.set("code", x.c);
    await api("/api/printers/secret", { method: "POST", body: q });
    const v = prnSec.get(x.d); /* retyped while it was sent: keep the newer one */
    if (v && (v.s || "") === x.s && (v.c || "") === x.c) {
      v.s = v.c = ""; // undo steps share this object
      prnSec.delete(x.d);
    }
  }
  if (list.length) {
    renderPrinters();
    printersStatus();
  }
}
$("dkSave").onclick = saveDeck;
/* The Printers page's save bar (portal.js) also stores the printer list and typed secrets. */
window.snPageSave = window.snPageSave || {};
/* Pages, tiles and printers are one deck.json: this bar saves and reverts editor changes too. */
window.snPageSave.printers = {
  dirty: () => dirty || typedSecrets().length > 0,
  note: () => (dirty ? "Unsaved deck changes (printers, pages and tiles)" : "Unsaved changes"),
  revertAsk: () => (dirty ? "Revert also drops the unsaved changes on Pages & tiles. Revert?" : ""),
  async save() {
    /* The device must know the printer before its serial and code apply. */
    const snap = secretSnap();
    if (dirty && !(await saveDeck())) return false;
    try {
      await storeSecrets(snap);
      return true;
    } catch (e) {
      alert("Serial and code not saved: " + e.message);
      return false;
    }
  },
  async revert() {
    if (dirty) await loadDeck();
    else
      (deck && deck.printers ? deck.printers : []).forEach((d) => {
        const v = prnSec.get(d);
        if (v) v.s = v.c = "";
        prnSec.delete(d);
      });
    renderPrinters();
    if (window.snSaveBarUpdate) window.snSaveBarUpdate();
  },
};
window.addEventListener("beforeunload", (e) => {
  if (dirty || typedSecrets().length) {
    e.preventDefault();
    e.returnValue = "";
  }
});
function useDeck(r) {
  deck = r.deck;
  deck.pages = deck.pages.filter((p) => p.type !== "metrics");
  /* Up to 1.7.0 "printer" on a page was its printer and a condition at once; read as deck_config.cpp does. */
  deck.pages.forEach((p) => {
    if (p.printer) {
      p.printerPage = p.printerPage || p.printer;
      if (!p.when) {
        p.when = { printer: p.printer, state: "on" };
        delete p.auto;
      }
    }
    delete p.printer;
  });
  headerOn = r.header !== false;
  notePrnSaved(deck.printers);
  photos = null;
  ownPics = null;
  undoReset();
  photoDailySync();
}
/* Revert on the Printers page: the deck as stored, so unsaved editor changes go too. */
async function loadDeck() {
  try {
    useDeck(await api("/api/deck"));
  } catch (e) {
    alert("Not reloaded: " + e.message);
    return false;
  }
  deselect();
  msel.clear();
  selectMode = false;
  cur = Math.max(0, Math.min(cur, pages().length - 1));
  setDirty(false);
  render();
  pagesSync();
  return true;
}

$("dkPrnAdd").onclick = () => {
  deck.printers = deck.printers || [];
  let n = deck.printers.length + 1;
  while (deck.printers.some((d) => d.id === "printer" + n)) n++;
  deck.printers.push({ id: "printer" + n, name: "Printer " + n, ip: "" });
  setDirty(true);
  renderPrinters();
  const ip = document.querySelector('[data-pr="' + (deck.printers.length - 1) + '"][data-prk="ip"]');
  if (ip) ip.focus();
};
(async function init() {
  const host = document.getElementById("prnListHost");
  if (host) host.appendChild($("dkPrnCard"));
  haStatus();
  printersStatus();
  setInterval(() => {
    if (visible()) {
      haStatus();
      printersStatus();
      loadValues();
    }
  }, 3000);
  new ResizeObserver(drawRings).observe($("dkPage"));
  /* A lifted tile moves instead of the page; no long-press menu over it. */
  $("dkPage").addEventListener("touchmove", (e) => lifted && e.cancelable && e.preventDefault(), { passive: false });
  $("dkPage").addEventListener("contextmenu", (e) => {
    if (e.pointerType !== "mouse" && e.target.closest(".dk-gt")) e.preventDefault();
  });
  /* The pages first: the deck sends one file at a time, and the icon fonts are 1-2 MB each. */
  try {
    const [r] = await Promise.all([api("/api/deck"), loadPc()]);
    ori = ori || "landscape";
    useDeck(r);
    render();
    pagesSync();
    loadValues();
    const at = location.hash.match(/^#setup-(\w+)$/); // the guide moved to the deck's new address
    if (at) history.replaceState(null, "", location.pathname);
    /* Not over a form someone is already filling in. */
    if ((setupNew || at) && !window.snFormDirty()) setupOpen(at ? at[1] : "features");
  } catch (e) {
    $("dkPage").innerHTML = '<p class="dk-empty">' + esc(e.message) + "</p>";
  }
  try {
    await loadEnts();
  } catch (e) {}
  icRefresh();
  brRefresh();
  scRefresh();
})();
