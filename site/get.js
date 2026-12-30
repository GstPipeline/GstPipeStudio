// get.js – which package suits this computer: the first button fetches it, and
// its place further down is marked. Without an answer both stay to choose from.
"use strict";

(async () => {
  const told = navigator.userAgentData;
  let machine = navigator.platform || "";  // "Linux x86_64", "Linux aarch64"
  let system = machine;
  if (told) {
    system = told.platform;
    try { machine = (await told.getHighEntropyValues(["architecture"])).architecture; } catch { machine = ""; }
  }
  if (!/linux/i.test(system) || /android/i.test(navigator.userAgent)) return;
  const kind = /arm|aarch64/i.test(machine) ? "arm" : /x86|x64/i.test(machine) ? "pc" : "";
  const card = kind && document.querySelector(`[data-machine="${kind}"]`);
  if (!card) return;
  card.classList.add("yours");
  const first = document.querySelector("#first-get");
  first.href = card.querySelector("a").href;
  first.querySelector("span").textContent = `Download for Ubuntu (${kind === "arm" ? "ARM" : "x64"})`;
})();
