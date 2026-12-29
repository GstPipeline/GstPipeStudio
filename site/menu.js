// menu.js – the pages' list on a small screen: opened and closed.
"use strict";

(() => {
  const toggle = document.querySelector(".hamb");
  const pages = document.querySelector("#pages");
  function open(on) {
    toggle.setAttribute("aria-expanded", on);
    pages.classList.toggle("open", on);
  }
  toggle.addEventListener("click", () => open(!pages.classList.contains("open")));
  document.addEventListener("click", (e) => { if (!toggle.contains(e.target)) open(false); });
  document.addEventListener("focusin", (e) => { if (!e.target.closest(".top")) open(false); });
  document.addEventListener("keydown", (e) => {
    if (e.key !== "Escape" || !pages.classList.contains("open")) return;
    open(false);
    toggle.focus();
  });
  matchMedia("(max-width: 720px)").addEventListener("change", () => open(false));
})();
