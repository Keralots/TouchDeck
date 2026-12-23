// Page tabs and moving pages and their stacked columns.
function renderTabs() {
  const ps = pages();
  if (cur >= ps.length) cur = Math.max(0, ps.length - 1);
  $("dkTabs").innerHTML =
    ps
      .map(
        (p, i) =>
          '<button type="button" class="chip page-tab' +
          (i === cur ? " on" : "") +
          '" data-i="' +
          i +
          '">' +
          (stackedAt(ps, i) ? "&#8595; " : "") +
          (p.home ? "&#8962; " : "") +
          esc(p.name || p.id) +
          "</button>",
      )
      .join("") + '<button type="button" class="chip page-tab" id="dkAddPage">+ Page</button>';
  $("dkTabs")
    .querySelectorAll("[data-i]")
    .forEach(
      (b) =>
        (b.onclick = () => {
          cur = +b.dataset.i;
          deselect();
          render();
        }),
    );
  const full = deck.pages.length >= MAX_PAGES;
  $("dkAddPage").disabled = full;
  $("dkAddPage").title = full ? "The deck holds at most " + MAX_PAGES + " pages" : "";
  $("dkAddPage").onclick = () => {
    if (deck.pages.length >= MAX_PAGES) return;
    deck.pages.push({
      id: "p" + Date.now().toString(36),
      name: "New page",
      tiles: [],
    });
    cur = pages().length - 1;
    deselect();
    ptab = "page";
    setDirty(true);
    render();
    if ($("dkPName")) $("dkPName").select();
  };
}
/* A page stacked below the one before it (same group) is in its column. */
const stackedAt = (ps, i) => i > 0 && !!ps[i].group && ps[i].group === ps[i - 1].group;
const columnRange = (ps, i) => {
  let start = i,
    end = i + 1;
  while (stackedAt(ps, start)) start--;
  while (end < ps.length && stackedAt(ps, end)) end++;
  return [start, end];
};
const canMovePage = (ps, i, dir) => {
  const [start, end] = columnRange(ps, i);
  return i > start ? dir < 0 || i + 1 < end : dir < 0 ? start > 0 : end < ps.length;
};
function movePage(dir) {
  const ps = pages(),
    p = ps[cur];
  if (!p || !canMovePage(ps, cur, dir)) return;
  let ordered = ps.slice();
  if (stackedAt(ps, cur)) {
    const j = cur + dir;
    [ordered[cur], ordered[j]] = [ordered[j], ordered[cur]];
  } else {
    const runs = [];
    ps.forEach((x, i) => {
      if (!stackedAt(ps, i)) runs.push([]);
      runs[runs.length - 1].push(x);
    });
    const i = runs.findIndex((run) => run[0] === p),
      j = i + dir;
    [runs[i], runs[j]] = [runs[j], runs[i]];
    /* Preserve every column boundary, including the gap left by the moved column. */
    runs.forEach((run, k) => {
      if (!k || !run[0].group || run[0].group !== runs[k - 1][0].group) return;
      if (run.length === 1) {
        delete run[0].group;
        return;
      }
      let g = run[0].id,
        n = 0;
      while (!g || ps.some((x) => x.group === g)) g = (run[0].id || "p") + "_" + ++n;
      run.forEach((x) => (x.group = g));
    });
    ordered = runs.flat();
  }
  const slots = ps.map((x) => deck.pages.indexOf(x));
  ordered.forEach((x, i) => (deck.pages[slots[i]] = x));
  cur = ordered.indexOf(p);
  setDirty(true);
  renderTabs();
  renderPage();
}
/* 2..max, plus the current value when a hand-edited deck went past max. */
function gridOpts(max, v) {
  const ns = [];
  for (let n = Math.min(2, v); n <= Math.max(max, v); n++) if ((n >= 2 && n <= max) || n === v) ns.push(n);
  return ns.map((n) => "<option" + (n === v ? " selected" : "") + ">" + n + "</option>").join("");
}
