// The Home Assistant connection card.
/* Home Assistant. The status poll fills the address only until the user types in it. */
let haUrlTyped = false;
$("dkHaUrl").addEventListener("input", () => (haUrlTyped = true));
async function haStatus() {
  try {
    const s = await api("/api/ha/status");
    if (!haUrlTyped) $("dkHaUrl").value = s.url || "";
    $("dkHaToken").placeholder = s.has_token ? "saved - leave empty to keep" : "paste the token";
    const l = s.link;
    $("dkHaDot").className =
      "dk-dot " +
      (l === "connected"
        ? "ok"
        : l === "token rejected" || l === "unreachable"
          ? "err"
          : l === "not set up"
            ? ""
            : "busy");
    $("dkHaState").textContent = l + (s.error ? " - " + s.error : "");
    $("dkHaVer").textContent = s.version ? "HA " + s.version : "-";
    $("dkHaNote").classList.toggle("hidden", l === "connected" || !window.snHa);
  } catch (e) {
    $("dkHaState").textContent = "status unavailable";
  }
}
/* An empty token keeps the stored one. */
const haConnect = (url, token) =>
  api("/api/ha/config", { method: "POST", body: new URLSearchParams({ url: url, token: token }) });
$("dkHaSave").onclick = async () => {
  try {
    await haConnect($("dkHaUrl").value.trim(), $("dkHaToken").value.trim());
    haUrlTyped = false;
    $("dkHaToken").value = "";
    haStatus();
  } catch (e) {
    alert(e.message);
  }
};
$("dkHaForget").onclick = async () => {
  if (!confirm("Remove the Home Assistant address and token from the device?")) return;
  try {
    await api("/api/ha/forget", { method: "POST" });
    haUrlTyped = false;
    haStatus();
  } catch (e) {
    alert(e.message);
  }
};
