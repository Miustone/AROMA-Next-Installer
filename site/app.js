/* IBM Carbon Theme Toggle (Gray 100 Dark <-> White Light) */
(function () {
  const root = document.documentElement;
  const btn = document.getElementById("themeToggle");
  const lbl = document.getElementById("themeLabel");
  const saved = localStorage.getItem("ani-site-theme");
  if (saved === "white" || saved === "g100") {
    root.setAttribute("data-theme", saved);
    if (lbl) lbl.textContent = saved === "white" ? "WHITE" : "G100";
  }

  if (btn) {
    btn.addEventListener("click", () => {
      const next = root.getAttribute("data-theme") === "g100" ? "white" : "g100";
      root.setAttribute("data-theme", next);
      localStorage.setItem("ani-site-theme", next);
      if (lbl) lbl.textContent = next === "white" ? "WHITE" : "G100";
    });
  }

  /* Quick Start Code Tabs + Copy */
  const tabs = document.querySelectorAll(".code-tab");
  const blocks = document.querySelectorAll(".code-block");
  const copyBtn = document.getElementById("copyCodeBtn");

  tabs.forEach((tab) => {
    tab.addEventListener("click", () => {
      const id = tab.getAttribute("data-tab");
      tabs.forEach((t) => t.classList.toggle("is-active", t === tab));
      blocks.forEach((b) => b.classList.toggle("is-active", b.id === "code-" + id));
    });
  });

  if (copyBtn) {
    copyBtn.addEventListener("click", async () => {
      const active = document.querySelector(".code-block.is-active");
      if (!active) return;
      try {
        await navigator.clipboard.writeText(active.textContent.trim());
        copyBtn.textContent = "Copied";
        setTimeout(() => { copyBtn.textContent = "Copy"; }, 1400);
      } catch (_) {}
    });
  }

  /* Gallery Lightbox */
  const lb = document.getElementById("lightbox");
  const lbImg = document.getElementById("lightboxImg");
  const lbCap = document.getElementById("lightboxCaption");
  const lbClose = document.getElementById("lightboxClose");

  document.querySelectorAll(".shot-card").forEach((card) => {
    card.addEventListener("click", () => {
      if (!lb || !lbImg || !lbCap) return;
      lbImg.src = card.getAttribute("data-src") || "";
      lbImg.alt = card.getAttribute("data-caption") || "";
      lbCap.textContent = card.getAttribute("data-caption") || "";
      lb.hidden = false;
    });
  });

  const closeLb = () => { if (lb) lb.hidden = true; };
  if (lbClose) lbClose.addEventListener("click", closeLb);
  if (lb) lb.addEventListener("click", (e) => { if (e.target === lb) closeLb(); });
  document.addEventListener("keydown", (e) => { if (e.key === "Escape") closeLb(); });

  /* Live Latest Release Tag Enrichment */
  const badge = document.getElementById("releaseBadge");
  fetch("https://api.github.com/repos/Miustone/AROMA-Next-Installer/releases/latest")
    .then((r) => (r.ok ? r.json() : null))
    .then((data) => {
      if (data && data.tag_name && badge) {
        badge.textContent = `${data.tag_name} · OPEN SOURCE · APACHE 2.0`;
      }
    })
    .catch(() => {});
})();
