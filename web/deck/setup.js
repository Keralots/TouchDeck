// The setup guide: opens by itself on a new deck, and from the General page.
document.body.insertAdjacentHTML(
  "beforeend",
  `<div class="dk-modal" id="dkSetup" role="dialog" aria-modal="true" aria-labelledby="dkSuTitle"><div class="dk-sheet dk-su">
<div class="dk-head"><span class="field-label" id="dkSuStep"></span><h2 class="page-h1" id="dkSuTitle" tabindex="-1"></h2><div class="dk-su-bar"><i id="dkSuBar"></i></div></div>
<div class="dk-su-body" id="dkSuBody"></div>
<div class="dk-su-foot"><button type="button" class="btn" id="dkSuSkip">Skip setup</button><span class="dk-su-msg" id="dkSuMsg" role="status"></span><button type="button" class="btn" id="dkSuBack">Back</button><button type="button" class="btn btn-accent" id="dkSuNext">Next</button></div></div></div>`,
);
const SU_RELEASES = "https://github.com/Keralots/TouchDeck/releases/latest";
const SU_LHM = "https://github.com/LibreHardwareMonitor/LibreHardwareMonitor/releases/latest";
const SU_FX = [
  "Classic: simple and light.",
  "Calm: a ripple on touch, a soft glow, pages fade into each other.",
  "Water: drops under your finger, tiles fill like water.",
  "Glass: a highlight under your finger, a glossy sheen, pages slide in depth.",
  "Heavy: the tile bends under your finger, aurora colours. The most work for the deck.",
  "Custom: your own mix from the Appearance page.",
];
const SU_MAX = 12; // tiles on the Home Assistant page, a 4x3 grid
let suOpen = false,
  suAt = "features",
  suBusy = false,
  suTimer = 0,
  suPlace = null /* the city picked in this step */,
  suHits = [],
  suNote = "" /* shown on the next step */,
  suGen = 0 /* step shown, so an old poll ends */,
  suAsk = 0 /* city search, so an old answer is dropped */,
  suDaily = false /* daily pictures were just chosen */,
  suBackTo = "" /* the step setup was skipped on */,
  suPicked = new Set() /* entities for the Home Assistant page */,
  suNoPage = new Set() /* printers whose page was unticked */;
const suP = (html) => '<p class="dk-su-p">' + html + "</p>";
const suLink = (url, text) => '<a href="' + url + '" target="_blank" rel="noopener">' + text + "</a>";
const suStatus = (id) =>
  '<div class="dk-status"><span class="dk-dot" id="' + id + 'Dot"></span><span id="' + id + 'State">checking...</span></div>';
const suCheck = (attr, on, title, hint, off) =>
  '<label class="check-row"><input type="checkbox" ' +
  attr +
  (on ? " checked" : "") +
  (off ? " disabled" : "") +
  '><span class="check-box"></span><span class="check-text"><strong>' +
  title +
  '</strong><span class="ct-hint">' +
  hint +
  "</span></span></label>";
/* The step shows the status line of the card that does the work. */
function suMirror(id, from) {
  if (!$(id + "Dot")) return;
  $(id + "Dot").className = $(from + "Dot").className;
  $(id + "State").textContent = $(from + "State").textContent;
}
const suSave = (fields) => api("/save/setup", { method: "POST", body: new URLSearchParams(fields) });
async function suReload() {
  if (!(await window.snReload())) throw new Error("The deck did not answer. Try again.");
}
const suMsg = (t) => ($("dkSuMsg").textContent = t || "");
const suHaOn = () => $("dkHaDot").classList.contains("ok");

const SU_STEPS = [
  {
    id: "features",
    title: "Welcome to TouchDeck",
    html: () =>
      suP("What do you want to use? This takes a few minutes, every step is optional and can be changed later.") +
      '<div class="check-list">' +
      suCheck('id="dkSuHa"', window.snHa, "Home Assistant", "Lights, switches, sensors and scenes on tiles.") +
      suCheck('id="dkSuPc"', window.snPc, "PC", "Live PC stats, media and shortcuts, with a small app on the PC.") +
      suCheck('id="dkSuPrn"', window.snPrn, "Bambu Lab printers", "Progress, temperatures and AMS, over the local network.") +
      "</div>",
    async next() {
      const f = { ha: +$("dkSuHa").checked, pc: +$("dkSuPc").checked, printers: +$("dkSuPrn").checked };
      await suSave(f);
      await suReload();
      return true;
    },
  },
  {
    id: "device",
    title: "Your deck",
    html: () => {
      const w = deck.weather || {};
      return (
        '<div class="field"><label class="field-label" for="dkSuName">Name on the network</label><div class="input-suffix"><input type="text" id="dkSuName" maxlength="31" autocomplete="off" spellcheck="false" value="' +
        esc(devHost) +
        '"><span>.local</span></div>' +
        suP("The address of this page. With more than one TouchDeck, give each its own name.") +
        '</div><div class="field"><label class="field-label" for="dkSuLang">Language on the screen</label><div class="select-wrap"><select id="dkSuLang">' +
        $("language").innerHTML +
        "</select></div>" +
        suP("Dates, weather, tile states and messages on the device. This web page stays in English.") +
        '</div><div class="field"><label class="field-label" for="dkSuCity">City for the weather</label><div class="dk-row dk-su-row"><input type="text" id="dkSuCity" placeholder="City name" autocomplete="off"><button type="button" class="btn" id="dkSuFind">Find</button></div><p class="dk-su-p" id="dkSuPlace">Now: ' +
        esc(wxPlace()) +
        '</p><div id="dkSuHits"></div></div><div class="field"><label class="field-label" for="dkSuUnits">Units</label><div class="select-wrap"><select id="dkSuUnits">' +
        opt("metric", "\u00B0C, km/h", w.units !== "imperial") +
        opt("imperial", "\u00B0F, mph", w.units === "imperial") +
        "</select></div></div>"
      );
    },
    bind() {
      suPlace = null;
      suHits = [];
      $("dkSuLang").value = $("language").value;
      /* A new deck speaks English: offer the browser's language when the deck has it. */
      const mine = (navigator.language || "").slice(0, 2).toLowerCase();
      if (setupNew && $("dkSuLang").value === "en" && [...$("dkSuLang").options].some((o) => o.value === mine))
        $("dkSuLang").value = mine;
      $("dkSuFind").onclick = suFind;
      suAsk++;
      $("dkSuCity").oninput = () => {
        suPlace = null;
        suAsk++;
      };
      $("dkSuCity").onkeydown = (e) => {
        if (e.key !== "Enter") return;
        e.preventDefault();
        suFind();
      };
    },
    async next() {
      if ($("dkSuCity").value.trim() && !suPlace) {
        await suFind();
        if (!suPlace) return false;
      }
      const name = $("dkSuName").value.trim(),
        lang = $("dkSuLang").value,
        w = Object.assign({}, deck.weather, suPlace || {}),
        old = devHost;
      if (!/[a-z0-9]/i.test(name)) {
        suMsg("Give the deck a name: letters, digits and hyphens.");
        return false;
      }
      if ($("dkSuUnits").value === "imperial") w.units = "imperial";
      else delete w.units;
      /* As sanitizeHostname() on the deck. */
      const host = name
        .toLowerCase()
        .replace(/[^a-z0-9 _-]/g, "")
        .replace(/[ _-]+/g, "-")
        .replace(/^-/, "")
        .slice(0, 31)
        .replace(/-$/, "");
      /* The start page's setup tile shows the deck's address. The deck first: after the rename the old name is gone. */
      const was = deck.weather,
        tiles = deck.pages.flatMap((p) => p.tiles).filter((t) => t.id === "setup" && /\.local$/.test(t.sub || "")),
        subs = tiles.map((t) => t.sub);
      if (JSON.stringify(w) !== JSON.stringify(was || {}) || subs.some((x) => x !== host + ".local")) {
        deck.weather = w;
        tiles.forEach((t) => (t.sub = host + ".local"));
        setDirty(true);
        if (!(await saveDeck())) {
          if (was) deck.weather = was;
          else delete deck.weather;
          tiles.forEach((t, i) => (t.sub = subs[i]));
          setDirty(false);
          return false;
        }
        render();
      }
      devHost = (await suSave({ language: lang, hostname: name })).hostname;
      /* The old name stops answering: go on under the IP address. */
      if (devHost !== old && location.hostname.toLowerCase() === old + ".local" && devIp) {
        location.href = "http://" + devIp + "/#setup-hardware";
        return false;
      }
      await suReload();
      return true;
    },
  },
  {
    id: "hardware",
    title: "Attached hardware",
    html: () =>
      suP("Turn on what is connected to the board.") +
      '<div class="check-list">' +
      suCheck('id="dkSuSpk"', $("audioEnabled").checked, "Speaker", "Sounds for the timer and printer events, on the board's speaker connector.") +
      '</div><div class="dk-row dk-su-sub"><div class="range-row" style="flex:1"><input type="range" id="dkSuVol" min="0" max="100" aria-label="Volume" value="' +
      /* The factory volume (94) is loud for a first test. */
      ($("audioEnabled").checked || $("audioVolume").value !== "94" ? esc($("audioVolume").value) : 50) +
      '"><span class="range-val" id="dkSuVolVal"></span></div><button type="button" class="btn" id="dkSuTest">Play a test sound</button></div>' +
      '<div class="check-list dk-su-next">' +
      suCheck('id="dkSuSd"', $("sdCard").checked, "microSD card", "Room for wallpapers, daily pictures and brand icons. Nothing on the card is erased; the deck restarts once.") +
      "</div>" +
      suP("A status LED, vibration motor, sensors and rotary encoders are set up later on the <b>Hardware</b> page: they need their pins."),
    bind() {
      const v = () => ($("dkSuVolVal").textContent = $("dkSuVol").value + "%");
      $("dkSuVol").oninput = v;
      v();
      $("dkSuTest").onclick = () =>
        suRun(async () => {
          await api("/api/audio/test", { method: "POST", body: new URLSearchParams({ kind: "finished", vol: $("dkSuVol").value }) });
          suMsg("Playing. Heard it? Then tick Speaker.");
        });
    },
    async next() {
      const sd = $("dkSuSd").checked;
      await suSave({ speaker: +$("dkSuSpk").checked, volume: $("dkSuVol").value });
      if (sd !== $("sdCard").checked) {
        await api("/save/sd", { method: "POST", body: new URLSearchParams(sd ? { sdCard: "1" } : {}) });
        suMsg("Restarting the deck...");
        await suRestarted();
        if (sd) {
          const c = (await api("/api/deck/walls?o=l&limit=1")).sd || {};
          if (!c.mounted) {
            await suReload();
            suMsg("The card did not start" + (c.error ? ": " + c.error : "") + ". Check it, or untick it and press Next.");
            return false;
          }
          suNote = "The microSD card is ready.";
          brRefresh();
        }
      }
      await suReload();
      return true;
    },
  },
  {
    id: "look",
    title: "Look",
    html: () =>
      '<div class="field"><label class="field-label" for="dkSuFx">Animations</label><div class="dk-row dk-su-row"><div class="select-wrap" style="flex:1"><select id="dkSuFx">' +
      $("tileFx").innerHTML +
      '</select></div><button type="button" class="btn" id="dkSuFxTest">Test</button></div><p class="dk-su-p" id="dkSuFxHint"></p>' +
      suP("To mix your own (touch, on / off, page change, cards), pick <b>Custom</b> on the <b>Appearance</b> page later.") +
      "</div>" +
      /* Only the Glass theme shows pictures. */
      ($("theme").value === "2"
        ? '<div class="field"><label class="field-label" for="dkSuWall">Pictures behind the tiles</label><div class="select-wrap"><select id="dkSuWall">' +
          opt(0, "Built-in scenes, until I add my own pictures") +
          opt(1, "New pictures every day (Windows Spotlight)") +
          opt(2, "Daily pictures and my own") +
          opt(3, "Built-in scenes only") +
          "</select></div>" +
          suP("Your own pictures are added on the <b>Wallpapers</b> page.") +
          "</div>"
        : ""),
    bind() {
      const hint = () => ($("dkSuFxHint").textContent = SU_FX[+$("dkSuFx").value] || "");
      $("dkSuFx").value = $("tileFx").value;
      if ($("dkSuFx").value !== "5") $("dkSuFx").querySelector('[value="5"]').remove(); // Custom has its own fields
      $("dkSuFx").onchange = hint;
      hint();
      if ($("dkSuWall")) $("dkSuWall").value = $("wallSource").value;
      $("dkSuFxTest").onclick = () =>
        suRun(async () => {
          await api("/api/deck/demo", { method: "POST", body: new URLSearchParams({ fx: $("dkSuFx").value }) });
          suMsg("Look at the deck's screen.");
        });
    },
    async next() {
      await suSave({ fx: $("dkSuFx").value });
      const w = $("dkSuWall") ? $("dkSuWall").value : $("wallSource").value;
      if (w !== $("wallSource").value) {
        await api("/save/wallpapers", { method: "POST", body: new URLSearchParams({ wallSource: w }) });
        suDaily = w === "1" || w === "2";
      }
      await suReload();
      return true;
    },
  },
  {
    id: "icons",
    title: "Icons",
    html: () =>
      suP(
        "The deck comes with a few built-in symbols. The full icon sets are free downloads: this browser fetches them and sends them to the deck, which takes about a minute.",
      ) +
      '<h3 class="card-title">Material Design Icons</h3>' +
      suP("The set Home Assistant uses, over 7000 icons.") +
      suStatus("dkSuIc") +
      '<h3 class="card-title" style="margin-top:18px">Tweenicons</h3>' +
      suP("Animated icons that play a change of state, such as a lock opening.") +
      suStatus("dkSuSc") +
      '<div class="dk-row" style="margin-top:18px"><button type="button" class="btn btn-accent" id="dkSuGet">Install icons</button></div>',
    bind() {
      const missing = () => ["dkIc", "dkSc"].filter((x) => !$(x + "Dot").classList.contains("ok"));
      $("dkSuGet").onclick = async () => {
        suLock(true);
        try {
          const m = missing();
          if (m.includes("dkIc")) await icDownload();
          if (m.includes("dkSc")) await scInstall(null);
        } finally {
          suLock(false);
          if (suAt === "icons") this.poll();
        }
      };
    },
    every: 300,
    poll() {
      suMirror("dkSuIc", "dkIc");
      suMirror("dkSuSc", "dkSc");
      const all = $("dkIcDot").classList.contains("ok") && $("dkScDot").classList.contains("ok");
      $("dkSuGet").classList.toggle("hidden", all);
    },
  },
  {
    id: "ha",
    title: "Home Assistant",
    on: () => window.snHa,
    html: () =>
      '<ol class="dk-su-ol"><li>In Home Assistant open your profile (your name, bottom left), then the <b>Security</b> tab.</li><li>Under <b>Long-lived access tokens</b> create a token and copy it.</li><li>Enter the address and the token here.</li></ol>' +
      '<div class="field"><label class="field-label" for="dkSuUrl">Address</label><input type="text" id="dkSuUrl" placeholder="http://192.168.0.7:8123" autocomplete="off" spellcheck="false" value="' +
      esc($("dkHaUrl").value) +
      '"></div><div class="field"><label class="field-label" for="dkSuTok">Access token</label><input type="password" id="dkSuTok" autocomplete="off" placeholder="' +
      esc($("dkHaToken").placeholder) +
      '">' +
      suP("Stored only on the deck.") +
      '</div><button type="button" class="btn btn-accent" id="dkSuConn">Connect</button>' +
      suStatus("dkSuHs"),
    bind() {
      $("dkSuConn").onclick = () => suRun(() => this.connect());
    },
    typed: () => $("dkSuTok").value.trim() || $("dkSuUrl").value.trim() !== $("dkHaUrl").value.trim(),
    async connect() {
      const url = $("dkSuUrl").value.trim();
      if (!url) return suMsg("Enter the address first.");
      await haConnect(url, $("dkSuTok").value.trim());
      $("dkHaUrl").value = url;
      $("dkSuTok").value = "";
      await this.poll();
    },
    every: 2000,
    async poll() {
      await haStatus();
      suMirror("dkSuHs", "dkHa");
    },
    async next() {
      if (!this.typed()) return true;
      await this.connect();
      if (!$("dkSuMsg").textContent) suMsg("Saved. Next once it says connected.");
      return false;
    },
  },
  {
    id: "pc",
    title: "Your PC",
    on: () => window.snPc,
    html: () =>
      '<ol class="dk-su-ol"><li>On the PC, download <b>TouchDeckCompanion-...exe</b> from the ' +
      suLink(SU_RELEASES, "latest release") +
      " and start it. For temperatures, fans and load on Windows it also needs " +
      suLink(SU_LHM, "LibreHardwareMonitor") +
      ' running.</li><li>In the companion, on its <b>Connection</b> page, enter this <b>Device address</b> and save: <code class="dk-su-code">' +
      esc(devIp || devHost + ".local") +
      "</code>" +
      (devIp ? " or <code class=\"dk-su-code\">" + esc(devHost) + ".local</code>" : "") +
      "</li><li>To let the deck control the PC, click <b>Pair for control</b> on its <b>Device</b> page, then tap <b>Allow</b> on the deck.</li></ol>" +
      '<div id="dkSuPcs"></div>',
    every: 3000,
    async poll() {
      await loadPc();
      const on = pcs.filter((x) => x.online);
      if (!$("dkSuPcs")) return;
      $("dkSuPcs").innerHTML = on.length
        ? on
            .map(
              (x) =>
                '<div class="dk-status"><span class="dk-dot ok"></span><span>' +
                esc(x.name) +
                ": online, " +
                (x.metrics || []).length +
                " metrics, " +
                (x.paired ? "paired for control" : "not paired for control") +
                "</span></div>",
            )
            .join("")
        : '<div class="dk-status"><span class="dk-dot busy"></span><span>waiting for the companion...</span></div>';
    },
  },
  {
    id: "printers",
    title: "Bambu Lab printers",
    on: () => prnOn(),
    html: () =>
      suP(
        "Printer LAN talks to the printer directly; LAN mode is not needed. The IP address and the access code are in the network settings on the printer's screen, the serial number in its device information. A printer already in Home Assistant (Bambu Lab integration) can be picked from there instead.",
      ) +
      '<div id="dkSuPrnHost"></div><div class="dk-row" style="margin-top:12px"><button type="button" class="btn btn-accent" id="dkSuPrnSave">Save and connect</button></div>',
    bind() {
      $("dkSuPrnHost").appendChild($("dkPrnBody"));
      this.known = (deck.printers || []).slice();
      if (!(deck.printers || []).length) $("dkPrnAdd").click();
      else renderPrinters();
      $("dkSuPrnSave").onclick = () => suRun(() => this.save());
    },
    /* Added here and never filled in. */
    blank() {
      return (deck.printers || []).filter((d) => !this.known.includes(d) && !d.ip && !d.serial && !prnSec.get(d));
    },
    dropBlank() {
      const b = this.blank();
      if (!b.length) return;
      deck.printers = deck.printers.filter((d) => !b.includes(d));
      if (!deck.printers.length) delete deck.printers;
    },
    changed() {
      return typedSecrets().length > 0 || JSON.stringify(deck.printers || []) !== this.before;
    },
    async save() {
      if (!this.changed()) return true;
      /* Taken first: an edit made while it is sent still counts as unsaved. */
      const sent = JSON.stringify(deck.printers || []),
        known = (deck.printers || []).slice();
      this.before = ""; // a failed save may have stored a part: then Next saves again
      if (!(await window.snPageSave.printers.save())) return false;
      this.before = sent;
      this.known = known;
      await printersStatus();
      suMsg("Saved. Next when the printer shows online.");
      return true;
    },
    every: 3000,
    poll: () => printersStatus(),
    async next() {
      this.dropBlank();
      if (!this.changed()) {
        if (dirty) setDirty(false);
        return true;
      }
      await this.save();
      return false;
    },
    async leave() {
      $("dkPrnCard").appendChild($("dkPrnBody"));
      /* Skipped or gone back: what was not saved goes. */
      if (dirty || typedSecrets().length) await loadDeck();
      else renderPrinters();
    },
  },
  {
    id: "tiles",
    title: "Put it on the screen",
    on: () => window.snHa || prnOn(),
    html: () =>
      (prnOn() ? '<div id="dkSuPages"></div>' : "") +
      (window.snHa
        ? '<h3 class="card-title">Home Assistant page</h3>' +
          suP('Tick up to 12 devices, they get a page of their own. <span id="dkSuCount"></span>') +
          '<input type="text" id="dkSuQ" placeholder="Search" aria-label="Search devices" autocomplete="off"><div class="dk-list dk-su-ents" id="dkSuEnts"><p class="dk-empty">Loading...</p></div>'
        : ""),
    bind() {
      if (!window.snHa) return;
      $("dkSuQ").oninput = suEnts;
      suLoadEnts();
    },
    every: 3000,
    async poll() {
      if (!prnOn()) return;
      await printersStatus();
      suPages();
    },
    async next() {
      const add = [];
      if (window.snHa && suPicked.size) add.push(suHaPage([...suPicked]));
      suReady().forEach((d) => {
        if (!suNoPage.has(d.id)) add.push(...printerPage(d, prnStat[d.id], add));
      });
      if (!add.length) return true;
      if (deck.pages.length + add.length > MAX_PAGES) {
        suMsg("The deck holds at most " + MAX_PAGES + " pages: this needs " + add.length + " more.");
        return false;
      }
      const before = deck.pages.slice();
      /* After the first page and the pages stacked under it. */
      let at = 1;
      while (stackedAt(deck.pages, at < deck.pages.length ? at : 0)) at++;
      deck.pages.splice(at, 0, ...add);
      setDirty(true);
      if (!(await saveDeck())) {
        deck.pages = before;
        setDirty(false);
        return false;
      }
      suPicked.clear();
      render();
      return true;
    },
  },
  {
    id: "done",
    title: "All set",
    html: () =>
      suP(
        "Your deck answers at " +
          suLink("http://" + esc(devHost) + ".local/", esc(devHost) + ".local") +
          (devIp ? " and " + suLink("http://" + esc(devIp) + "/", esc(devIp)) : "") +
          ".",
      ) +
      '<ul class="dk-su-ol"><li><b>Pages &amp; tiles:</b> add, move and resize tiles. A hold on an empty spot of the screen edits them on the device.</li><li><b>Wallpapers</b> and <b>Appearance:</b> pictures, theme and animations.</li>' +
      (window.snPc ? "<li><b>PC page:</b> on a new deck it appears by itself while the companion sends data.</li>" : "") +
      "<li><b>General:</b> turn features on or off, or run this setup again.</li><li>" +
      suLink("https://github.com/Keralots/TouchDeck/blob/main/GUIDE.md", "The guide") +
      " describes everything else.</li></ul>",
    async bind() {
      suSave({ done: 1 }).then(
        () => (setupNew = false),
        (e) => suMsg(e.message),
      );
      suFetchDaily();
    },
    async next() {
      /* The first try failed: again, else the guide opens on the next visit. */
      if (setupNew) await suSave({ done: 1 });
      setupNew = false;
      suClose();
      return false;
    },
  },
];
/* Not a step: says where the guide is after Skip setup. */
SU_STEPS.push({
  id: "skipped",
  title: "Setup skipped",
  on: () => false,
  html: () =>
    suP("What you set so far is kept. To open this guide again, go to:") +
    '<p class="dk-su-path">General <span>&rsaquo;</span> Features <span>&rsaquo;</span> Run the setup guide again</p>',
  async next() {
    suFetchDaily();
    suClose();
    return false;
  },
});
/* The first set now instead of tonight. Last, because the deck pauses Home Assistant and the PC meanwhile. */
function suFetchDaily() {
  if (!suDaily) return;
  suDaily = false;
  api("/api/deck/daily/run", { method: "POST" }).then(
    () => suMsg("Downloading the first pictures. Home Assistant and PC tiles wait a few minutes."),
    (e) => suMsg("The first pictures come at the daily download hour (now: " + e.message + ")."),
  );
}
/* The deck restarts a second after its answer. */
async function suRestarted() {
  await new Promise((r) => setTimeout(r, 3000));
  for (let i = 0; i < 30; i++) {
    try {
      return await api("/api/status", { signal: AbortSignal.timeout(3000) });
    } catch (e) {
      await new Promise((r) => setTimeout(r, 1000));
    }
  }
  throw new Error("The deck did not come back. Check its power, then reload this page.");
}
const suStep = () => SU_STEPS.find((s) => s.id === suAt);
const suList = () => SU_STEPS.filter((s) => !s.on || s.on());

function suLock(on) {
  suBusy = on;
  const last = suAt === "done" || suAt === "skipped";
  ["dkSuBack", "dkSuNext", "dkSuSkip"].forEach((id) => ($(id).disabled = on));
  document.querySelectorAll("#dkSuBody .btn-accent").forEach((b) => (b.disabled = on));
  $("dkSuBack").classList.toggle("hidden", suAt === "features" || suAt === "done");
  $("dkSuSkip").classList.toggle("hidden", last);
}
/* One request at a time: the buttons wait for it. */
async function suRun(fn) {
  if (suBusy) return;
  suMsg("");
  suLock(true);
  try {
    return await fn();
  } catch (e) {
    suMsg(e.message);
  } finally {
    suLock(false);
  }
}
function suStopPoll() {
  clearTimeout(suTimer);
  suTimer = 0;
}
function suShow(id) {
  suStopPoll();
  const gen = ++suGen;
  suAt = id;
  const s = suStep(),
    list = suList(),
    i = list.indexOf(s);
  $("dkSuStep").textContent = i < 0 ? "" : "Step " + (i + 1) + " of " + list.length;
  $("dkSuBar").parentNode.classList.toggle("hidden", i < 0);
  $("dkSuBar").style.width = ((i + 1) * 100) / list.length + "%";
  $("dkSuTitle").textContent = s.title;
  $("dkSuBody").innerHTML = s.html();
  $("dkSuBody").scrollTop = 0;
  $("dkSuNext").textContent = id === "done" ? "Finish" : id === "skipped" ? "Got it" : "Next";
  $("dkSuBack").textContent = id === "skipped" ? "Go on with setup" : "Back";
  $("dkSuSkip").textContent = setupNew ? "Skip setup" : "Close";
  suMsg(suNote);
  suNote = "";
  suLock(false);
  if (s.bind) s.bind();
  if (id === "printers") s.before = JSON.stringify((deck.printers || []).filter((d) => d.ip || d.serial));
  $("dkSuTitle").focus({ preventScroll: true });
  if (!s.poll) return;
  /* The next poll waits for the last one to end. */
  const tick = async () => {
    try {
      await s.poll();
    } catch (e) {}
    if (gen === suGen) suTimer = setTimeout(tick, s.every);
  };
  tick();
}
async function suGo(dir) {
  const s = suStep();
  await suRun(async () => {
    if (dir > 0 && s.next && !(await s.next())) return;
    if (s.leave) await s.leave();
    const list = suList(),
      to = list[list.indexOf(s) + dir];
    if (to) suShow(to.id);
  });
}
$("dkSuNext").onclick = () => suGo(1);
$("dkSuBack").onclick = () => (suAt === "skipped" ? suShow(suBackTo) : suGo(-1));
$("dkSuSkip").onclick = () =>
  suRun(async () => {
    const s = suStep();
    if (setupNew) await suSave({ done: 1 });
    if (s.leave) await s.leave();
    if (!setupNew) return suClose();
    setupNew = false;
    suBackTo = s.id;
    suShow("skipped");
  });
function suClose() {
  suStopPoll();
  suGen++;
  suOpen = false;
  if (!dirty) undoReset(); // no undo into the middle of the guide
  $("dkSuBody").innerHTML = ""; // a typed token too
  $("dkSetup").classList.remove("show");
  document.documentElement.classList.remove("dk-su-on");
}
function setupOpen(id) {
  if (!deck || suOpen) return;
  if (dirty || typedSecrets().length) {
    alert("Save or revert the changes on Pages & tiles and Printers first.");
    return;
  }
  suOpen = true;
  suPicked.clear();
  suNoPage.clear();
  $("dkSetup").classList.add("show");
  document.documentElement.classList.add("dk-su-on");
  suShow(suList().some((s) => s.id === id) ? id : "features");
}
/* From the General page: the deck may have been edited on its own screen since this page loaded. */
window.dkSetupOpen = async (id) => {
  if (!deck || suOpen) return;
  if (!dirty && !typedSecrets().length && !(await loadDeck())) return;
  setupOpen(id);
};

/* The browser asks Open-Meteo's geocoder, as the Weather card does; several cities share a name. */
async function suFind() {
  const q = $("dkSuCity").value.trim(),
    msg = $("dkSuPlace"),
    ask = ++suAsk,
    old = () => ask !== suAsk || suAt !== "device" || !suOpen;
  if (!q) return;
  msg.textContent = "Searching...";
  $("dkSuHits").innerHTML = "";
  try {
    const r = await fetch(
      "https://geocoding-api.open-meteo.com/v1/search?count=5&name=" + encodeURIComponent(q),
    );
    const hits = ((await r.json()) || {}).results || [];
    if (old()) return;
    suHits = hits;
  } catch (e) {
    if (old()) return;
    msg.textContent = "Search failed: no internet in this browser? Clear the field to go on without it.";
    return;
  }
  if (!suHits.length) msg.textContent = "Nothing found for that name. Clear the field to go on without it.";
  else if (suHits.length === 1) suUse(suHits[0]);
  else {
    msg.textContent = "Pick one:";
    $("dkSuHits").innerHTML =
      '<div class="dk-chips">' +
      suHits
        .map(
          (g, i) =>
            '<button type="button" class="chip" data-h="' +
            i +
            '">' +
            esc([g.name, g.admin1, g.country_code].filter(Boolean).join(", ")) +
            "</button>",
        )
        .join("") +
      "</div>";
    $("dkSuHits")
      .querySelectorAll("[data-h]")
      .forEach((b) => (b.onclick = () => suUse(suHits[+b.dataset.h], b)));
  }
}
function suUse(g, chip) {
  suPlace = { lat: +g.latitude.toFixed(4), lon: +g.longitude.toFixed(4), name: g.name };
  $("dkSuCity").value = g.name;
  $("dkSuPlace").textContent = "Weather for " + [g.name, g.admin1, g.country].filter(Boolean).join(", ");
  $("dkSuHits")
    .querySelectorAll(".chip")
    .forEach((c) => c.classList.toggle("on", c === chip));
  suMsg("");
}

/* Printers that report and have no page or tile yet. */
const suReady = () =>
  (deck.printers || []).filter((d) => {
    const s = prnStat[d.id] || {};
    return prnOn() && !prnUsed(d.id) && s.link === "online" && s.state;
  });
function suPages() {
  const el = $("dkSuPages");
  if (!el) return;
  const ready = suReady(),
    ps = (deck.printers || []).filter((d) => !prnUsed(d.id));
  el.innerHTML = ps.length
    ? '<h3 class="card-title">Printer pages</h3><div class="check-list">' +
      ps
        .map((d) => {
          const ok = ready.includes(d);
          return suCheck(
            'data-su-prn="' + esc(d.id) + '"',
            ok && !suNoPage.has(d.id),
            "Page for " + esc(d.name || d.id),
            ok
              ? "Shown while the printer is on."
              : esc(prnLine(d, prnStat[d.id] || {})) + ". Its page can be made later on the Printers page, once it is online.",
            !ok,
          );
        })
        .join("") +
      "</div>"
    : "";
  el.querySelectorAll("[data-su-prn]").forEach(
    (x) => (x.onchange = () => suNoPage[x.checked ? "delete" : "add"](x.dataset.suPrn)),
  );
}

const SU_DOMS = [
  "light",
  "switch",
  "climate",
  "cover",
  "fan",
  "lock",
  "media_player",
  "scene",
  "script",
  "input_boolean",
  "button",
  "humidifier",
  "valve",
  "sensor",
  "binary_sensor",
];
async function suLoadEnts() {
  const empty = (t) => $("dkSuEnts") && ($("dkSuEnts").innerHTML = '<p class="dk-empty">' + esc(t) + "</p>");
  await haStatus();
  if (!suHaOn()) return empty("Home Assistant is not connected. Go back to connect it, or add its tiles later.");
  try {
    await loadEnts(true);
  } catch (e) {
    if (!ents || !ents.length) return empty(e.message);
  }
  suEnts();
}
function suEnts() {
  const el = $("dkSuEnts");
  if (!el || !ents) return;
  const q = $("dkSuQ").value.trim().toLowerCase();
  const list = ents
    .filter(
      (e) =>
        SU_DOMS.includes(domainOf(e.id)) &&
        e.state !== "unavailable" &&
        (!q || e.id.includes(q) || (e.name || "").toLowerCase().includes(q)),
    )
    .map((e) => [SU_DOMS.indexOf(domainOf(e.id)), e])
    .sort((a, b) => a[0] - b[0])
    .map((x) => x[1]);
  const shown = list.slice(0, 200);
  el.innerHTML =
    shown
      .map(
        (e) =>
          '<label class="dk-ent"><input type="checkbox" data-su-e="' +
          esc(e.id) +
          '"' +
          (suPicked.has(e.id) ? " checked" : "") +
          "><div><b>" +
          esc(e.name || e.id) +
          "</b><small>" +
          esc(e.id) +
          '</small></div><span class="st">' +
          esc(e.state) +
          (e.unit ? " " + esc(e.unit) : "") +
          "</span></label>",
      )
      .join("") +
    (list.length > shown.length
      ? '<p class="dk-empty">' + (list.length - shown.length) + " more - refine the search</p>"
      : shown.length
        ? ""
        : '<p class="dk-empty">Nothing matches.</p>');
  el.querySelectorAll("[data-su-e]").forEach(
    (x) =>
      (x.onchange = () => {
        if (!x.checked) suPicked.delete(x.dataset.suE);
        else if (suPicked.size < SU_MAX) suPicked.add(x.dataset.suE);
        else x.checked = false;
        suCount();
      }),
  );
  suCount();
}
const suCount = () => ($("dkSuCount").textContent = suPicked.size + " of " + SU_MAX + " ticked.");
/* The grid follows the number of tiles, so a few are not lost on a big page. */
function suHaPage(ids) {
  const u = Date.now().toString(36),
    [a, b] = ids.length <= 6 ? [3, 2] : [4, 3];
  return {
    id: "ha" + u,
    name: "Home Assistant",
    layouts: { landscape: { cols: a, rows: b }, portrait: { cols: b, rows: a } },
    tiles: ids.map((id, i) => ({ id: "t" + u + i, type: autoType(domainOf(id)), entity: id })),
  };
}
