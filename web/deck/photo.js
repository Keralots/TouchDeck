// Photo tiles: one uploaded picture with a caption, or a slideshow of the wallpaper galleries.
/* The deck's tile pictures: null until asked for, then { files, max }. */
let photos = null,
  photosBusy = false;
const photoUrl = (n) => "/api/deck/photos?n=" + encodeURIComponent(n);
/* The Wallpapers page shows the download settings while a slideshow needs them. */
function photoDailySync() {
  window.snTilesDaily = deck.pages.some((p) => p.tiles.some((t) => t.type === "photo" && ["daily", "both"].includes(t.source)));
  if (window.snDailySync) window.snDailySync();
}
const photoEvery = (t) => Math.max(1, Math.min(1440, Math.round(+t.every) || 5));
const photoFocus = (t) => (Array.isArray(t.focus) ? t.focus : [50, 50]);
/* Inline style of a tile in the grid. */
const photoBg = (t) =>
  t.type === "photo" && !t.source && /^[0-9a-f]{8}\.jpg$/.test(t.photo || "")
    ? "background-image:url(" + photoUrl(t.photo) + ");background-position:" + photoFocus(t).map((v) => +v + "%").join(" ")
    : "";
async function photoApi(path, method, body) {
  const r = await fetch("/api/deck/photos" + path, { method, body, cache: "no-store" });
  const j = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(j.message || "HTTP " + r.status);
  return j;
}
async function loadPhotos() {
  if (photosBusy) return;
  photos = null;
  photosBusy = true;
  try {
    photos = await photoApi("", "GET");
  } catch (e) {
    photos = { files: [], max: 0, error: e.message };
  }
  photosBusy = false;
  renderPage();
}
/* Sized to cover the deck's screen, so any tile gets a sharp picture; the deck crops it to the tile. */
async function photoJpeg(file) {
  const img = await createImageBitmap(file);
  try {
    const k = Math.min(1, Math.max(scr.w / img.width, scr.h / img.height)),
      c = document.createElement("canvas");
    c.width = Math.max(32, Math.min(4096, Math.round(img.width * k)));
    c.height = Math.max(32, Math.min(4096, Math.round(img.height * k)));
    const ctx = c.getContext("2d");
    ctx.imageSmoothingQuality = "high";
    ctx.drawImage(img, 0, 0, c.width, c.height);
    const max = (photos && photos.maxJpeg) || 200 * 1024;
    for (const q of [0.9, 0.8, 0.7, 0.6, 0.5, 0.35]) {
      const b = await new Promise((ok) => c.toBlob(ok, "image/jpeg", q));
      if (b && b.size <= max) return b;
    }
    throw new Error("The picture is too large for the deck");
  } finally {
    img.close();
  }
}
/* In the editor or in the deck as saved, which an undo or a reload brings back. */
const photoUsed = (n) =>
  [deck, JSON.parse(undoSaved || '{"pages":[]}')].some((d) =>
    d.pages.some((p) => p.tiles.some((t) => t.type === "photo" && t.photo === n)),
  );
function photoPicture(t, i) {
  if (!photos) return '<div class="field wide">' + lbl("Picture") + '<p class="dk-tsub">Loading...</p></div>';
  if (photos.error)
    return (
      '<div class="field wide">' +
      lbl("Picture", "", photos.error) +
      '<div class="dk-row"><button type="button" class="btn" id="dkPhRetry">Try again</button></div></div>'
    );
  const full = photos.files.length >= photos.max,
    f = photoFocus(t);
  return (
    '<div class="field wide">' +
    lbl(
      "Picture",
      "Tile pictures are kept on the deck, apart from the wallpapers, until you delete them here. This deck holds " +
        photos.max +
        (photos.sd ? " on its microSD card." : ", fewer when its storage is full."),
    ) +
    '<div class="dk-phs">' +
    photos.files
      .map(
        (n) =>
          '<div class="dk-ph' +
          (n === t.photo ? " on" : "") +
          '" role="button" tabindex="0" data-php="' +
          n +
          '" title="Use this picture" style="background-image:url(' +
          photoUrl(n) +
          ')"><button type="button" class="dk-phx" data-phx="' +
          n +
          '" title="Delete from the deck" aria-label="Delete from the deck">&#215;</button></div>',
      )
      .join("") +
    '</div><div class="dk-row" style="margin-top:8px"><button type="button" class="btn" id="dkPhUp"' +
    (full ? ' disabled title="Delete a picture first"' : "") +
    '>Upload a picture</button><input type="file" id="dkPhFile" accept="image/*" class="hidden"></div></div>' +
    (t.photo && photos.files.includes(t.photo)
      ? '<div class="field wide">' +
        lbl("Keep in view", "The tile's shape crops the picture. Click the part that should stay visible.") +
        '<div class="dk-phf" id="dkPhFocus"><img alt="" draggable="false" src="' +
        photoUrl(t.photo) +
        '"><i style="left:' +
        +f[0] +
        "%;top:" +
        +f[1] +
        '%"></i></div></div>'
      : "")
  );
}
const PHOTO_MIN = [1, 2, 5, 10, 15, 30, 60];
function photoSlides(t, i) {
  const every = photoEvery(t);
  return (
    '<div class="field">' +
    lbl(
      "Pictures",
      "The galleries of the Wallpapers page: add your own there, and set when the deck downloads the daily ones. An empty gallery shows the built-in pictures.",
    ) +
    '<select id="dkPhSrc">' +
    [
      ["own", "My pictures"],
      ["daily", "Daily (Spotlight)"],
      ["both", "Both"],
      ["builtin", "Built-in"],
    ]
      .map((o) => opt(o[0], o[1], t.source === o[0]))
      .join("") +
    '</select></div><div class="field">' +
    lbl("Change every", "Counted while the tile is on screen.") +
    '<select id="dkPhEvery">' +
    [...new Set(PHOTO_MIN.concat(every))]
      .sort((a, b) => a - b)
      .map((m) => opt(m, m + " min", m === every))
      .join("") +
    '</select></div><div class="field">' +
    lbl("Order") +
    '<select id="dkPhOrder">' +
    opt("", "In order", t.order !== "shuffle") +
    opt("shuffle", "Shuffle", t.order === "shuffle") +
    "</select></div>"
  );
}
function photoRow(t, i) {
  const slides = !!t.source;
  return (
    '<div class="dk-tile"><div class="dk-ic" style="background:#7DB5FF">' +
    (slides ? "&#9654;" : "&#9635;") +
    '</div><div class="dk-tmain"><input type="text" data-l="' +
    i +
    '" value="' +
    esc(t.label || "") +
    '" placeholder="Caption, none if empty"><div class="dk-tsub">' +
    (slides ? "A new picture every " + photoEvery(t) + " min" : "One picture with a caption") +
    '</div></div><div class="dk-tact"><select id="dkPhMode" style="width:auto">' +
    opt("", "One picture", !slides) +
    opt("slides", "Slideshow", slides) +
    "</select>" +
    sizeSel(t, i) +
    '</div><div class="dk-more">' +
    grp("Photo", slides ? photoSlides(t, i) : photoPicture(t, i), true) +
    grp(
      "Caption",
      '<div class="field">' +
        lbl("Caption position", "The picture is darkened under the caption so that it reads.") +
        '<select id="dkPhCap">' +
        [
          ["", "Bottom left"],
          ["bottom", "Bottom, centred"],
          ["top-left", "Top left"],
          ["top", "Top, centred"],
          ["center", "Middle"],
        ]
          .map((o) => opt(o[0], o[1], (t.caption || "") === o[0]))
          .join("") +
        '</select></div><div class="field">' +
        lbl("Caption size", "A caption too long for the tile takes a smaller size.") +
        '<select id="dkPhCs">' +
        opt("small", "Small", t.captionSize === "small") +
        opt("", "Medium", !t.captionSize || t.captionSize === "medium") +
        opt("large", "Large", t.captionSize === "large") +
        "</select></div>",
    ) +
    grp("Tap", actField(t, i, "tap", slides ? "Next picture" : "Nothing") + actField(t, i, "hold", "Nothing")) +
    grp("Colours", colRow(t, i, "textColor", "Caption colour", "#FFFFFF", "Auto is white.", { sw: TXT.concat(SW) }), true) +
    whenField(t, i) +
    "</div></div>"
  );
}
function bindPhoto(v) {
  const t = v.p.tiles[sel];
  if (!t || t.type !== "photo" || !$("dkPhMode")) return;
  const set = (id, key, conv) =>
    $(id) &&
    ($(id).onchange = (e) => {
      const x = conv ? conv(e.target.value) : e.target.value;
      if (x) t[key] = x;
      else delete t[key];
      edited();
    });
  $("dkPhMode").onchange = (e) => {
    if (e.target.value) Object.assign(t, { source: "daily", every: 5, order: "shuffle" });
    else ["source", "every", "order"].forEach((k) => delete t[k]);
    edited();
  };
  set("dkPhSrc", "source");
  set("dkPhEvery", "every", Number);
  set("dkPhOrder", "order");
  set("dkPhCap", "caption");
  set("dkPhCs", "captionSize");
  if (t.source) return;
  if (!photos) return void loadPhotos();
  if ($("dkPhRetry")) return void ($("dkPhRetry").onclick = loadPhotos);
  const use = (n) => {
    t.photo = n;
    delete t.focus;
    edited();
  };
  v.el.querySelectorAll("[data-php]").forEach((x) => {
    x.onclick = () => x.dataset.php !== t.photo && use(x.dataset.php);
    x.onkeydown = (e) => {
      if (e.target === x && (e.key === "Enter" || e.key === " ")) {
        e.preventDefault();
        x.onclick();
      }
    };
  });
  v.el.querySelectorAll("[data-phx]").forEach(
    (x) =>
      (x.onclick = async (e) => {
        e.stopPropagation();
        const n = x.dataset.phx;
        if (!confirm("Delete this picture from the deck?" + (photoUsed(n) ? " A tile uses it, in the editor or as saved, and will be empty." : ""))) return;
        try {
          await photoApi("/delete?n=" + encodeURIComponent(n), "POST");
        } catch (err) {
          alert(err.message);
        }
        loadPhotos();
      }),
  );
  $("dkPhUp").onclick = () => $("dkPhFile").click();
  $("dkPhFile").onchange = async (e) => {
    e.stopPropagation();
    const file = e.target.files[0];
    if (!file) return;
    const b = $("dkPhUp"),
      was = t.photo;
    b.disabled = true;
    b.textContent = "Uploading...";
    try {
      const fd = new FormData();
      fd.append("photo", await photoJpeg(file), "photo.jpg");
      const r = await photoApi("", "POST", fd);
      if (photos && !photos.files.includes(r.name)) photos.files.push(r.name);
      /* The editor may show another tile or a later state by now (undo makes a new deck object). */
      if (!t.source && t.photo === was && pages().some((p) => p.tiles.includes(t))) use(r.name);
      else renderPage();
    } catch (err) {
      alert(err.message || "The picture could not be read");
      renderPage();
    }
  };
  if ($("dkPhFocus"))
    $("dkPhFocus").onclick = (e) => {
      const r = $("dkPhFocus").getBoundingClientRect(),
        pc = (at, from, len) => Math.max(0, Math.min(100, Math.round(((at - from) / len) * 100)));
      t.focus = [pc(e.clientX, r.left, r.width), pc(e.clientY, r.top, r.height)];
      edited();
    };
}
