/* SlopStudio documentation: theme, reading preferences, search, code block
   actions, filterable TOC, ScrollSpy, progress indicator and mobile navigation.
   No dependencies; works from file:// as well as the web. */
(function () {
  "use strict";

  var root = document.documentElement;
  var THEME_KEY = "slopstudio-docs-theme";
  var CONTRAST_KEY = "slopstudio-docs-contrast";
  var SCALE_KEY = "slopstudio-docs-scale";
  var WIDTH_KEY = "slopstudio-docs-width";
  var liveStatus = document.getElementById("live-status");

  function announce(message) {
    if (!liveStatus) return;
    liveStatus.textContent = "";
    setTimeout(function () { liveStatus.textContent = message; }, 20);
  }

  function storageGet(key, fallback) {
    try { return localStorage.getItem(key) || fallback; } catch (e) { return fallback; }
  }
  function storageSet(key, value) {
    try {
      if (value == null) localStorage.removeItem(key);
      else localStorage.setItem(key, String(value));
    } catch (e) { /* storage may be unavailable */ }
  }

  function copyText(text) {
    if (navigator.clipboard && navigator.clipboard.writeText) {
      return navigator.clipboard.writeText(text).catch(function () { return fallbackCopy(text); });
    }
    return fallbackCopy(text);
  }
  function fallbackCopy(text) {
    return new Promise(function (resolve, reject) {
      try {
        var area = document.createElement("textarea");
        area.value = text;
        area.setAttribute("readonly", "");
        area.style.position = "fixed";
        area.style.opacity = "0";
        document.body.appendChild(area);
        area.select();
        var ok = document.execCommand("copy");
        document.body.removeChild(area);
        if (ok) resolve(); else reject(new Error("Copy failed"));
      } catch (err) { reject(err); }
    });
  }

  /* ---------------------------------------------------------------- theme */
  var themeButton = document.querySelector(".theme-toggle");
  var themeLabels = { auto: "automatic", light: "light", dark: "dark" };

  function applyTheme(theme, notify) {
    if (!themeLabels[theme]) theme = "auto";
    root.setAttribute("data-theme", theme);
    if (themeButton) {
      var label = "Colour theme: " + themeLabels[theme] + ". Switch theme";
      themeButton.setAttribute("aria-label", label);
      themeButton.setAttribute("title", "Colour theme: " + themeLabels[theme]);
    }
    storageSet(THEME_KEY, theme === "auto" ? null : theme);
    if (notify) announce("Colour theme set to " + themeLabels[theme]);
  }
  applyTheme(storageGet(THEME_KEY, "auto"), false);
  if (themeButton) {
    themeButton.addEventListener("click", function () {
      var order = ["auto", "light", "dark"];
      var next = order[(order.indexOf(root.getAttribute("data-theme")) + 1) % order.length];
      applyTheme(next, true);
    });
  }

  /* --------------------------------------------------- reading preferences */
  var prefsToggle = document.querySelector(".prefs-toggle");
  var prefsPanel = document.getElementById("reading-prefs");
  var scaleValueButton = document.querySelector("[data-scale-reset]");
  var contrastToggle = document.querySelector("[data-contrast-toggle]");
  var widthToggle = document.querySelector("[data-width-toggle]");

  function currentScale() {
    var parsed = parseInt(storageGet(SCALE_KEY, "100"), 10);
    return (parsed >= 90 && parsed <= 150) ? parsed : 100;
  }
  function applyScale(percent, notify) {
    percent = Math.max(90, Math.min(150, percent));
    root.style.setProperty("--reading-scale", (percent / 100).toFixed(2));
    if (scaleValueButton) scaleValueButton.textContent = percent + "%";
    storageSet(SCALE_KEY, percent === 100 ? null : percent);
    if (notify) announce("Text size " + percent + " percent");
  }
  function applyContrast(high, notify) {
    root.setAttribute("data-contrast", high ? "high" : "standard");
    if (contrastToggle) {
      contrastToggle.setAttribute("aria-pressed", high ? "true" : "false");
      contrastToggle.textContent = high ? "On" : "Off";
    }
    storageSet(CONTRAST_KEY, high ? "high" : null);
    if (notify) announce(high ? "High contrast on" : "High contrast off");
  }
  function applyWidth(wide, notify) {
    root.setAttribute("data-width", wide ? "wide" : "standard");
    if (widthToggle) {
      widthToggle.setAttribute("aria-pressed", wide ? "true" : "false");
      widthToggle.textContent = wide ? "On" : "Off";
    }
    storageSet(WIDTH_KEY, wide ? "wide" : null);
    if (notify) announce(wide ? "Wide reading column on" : "Standard reading column");
  }

  applyScale(currentScale(), false);
  applyContrast(storageGet(CONTRAST_KEY, "standard") === "high", false);
  applyWidth(storageGet(WIDTH_KEY, "standard") === "wide", false);

  function setPrefsOpen(open) {
    if (!prefsToggle || !prefsPanel) return;
    prefsPanel.hidden = !open;
    prefsToggle.setAttribute("aria-expanded", open ? "true" : "false");
  }
  if (prefsToggle && prefsPanel) {
    prefsToggle.addEventListener("click", function (event) {
      event.stopPropagation();
      setPrefsOpen(prefsPanel.hidden);
    });
    document.querySelectorAll("[data-scale-step]").forEach(function (btn) {
      btn.addEventListener("click", function () {
        applyScale(currentScale() + parseInt(btn.getAttribute("data-scale-step"), 10), true);
      });
    });
    if (scaleValueButton) {
      scaleValueButton.addEventListener("click", function () { applyScale(100, true); });
    }
    if (contrastToggle) {
      contrastToggle.addEventListener("click", function () {
        applyContrast(root.getAttribute("data-contrast") !== "high", true);
      });
    }
    if (widthToggle) {
      widthToggle.addEventListener("click", function () {
        applyWidth(root.getAttribute("data-width") !== "wide", true);
      });
    }
    document.addEventListener("click", function (event) {
      if (!prefsPanel.hidden && !prefsPanel.contains(event.target) && event.target !== prefsToggle) {
        setPrefsOpen(false);
      }
    });
    document.addEventListener("keydown", function (event) {
      if (event.key === "Escape" && !prefsPanel.hidden) {
        setPrefsOpen(false);
        prefsToggle.focus();
      }
    });
  }

  /* ------------------------------------------------------------ navigation */
  var navToggle = document.querySelector(".nav-toggle");
  var sidebar = document.getElementById("sidebar");
  var backdrop = document.getElementById("sidebar-backdrop");
  function setNav(open) {
    document.body.classList.toggle("nav-open", open);
    if (backdrop) backdrop.hidden = !open;
    if (navToggle) {
      navToggle.setAttribute("aria-expanded", open ? "true" : "false");
      navToggle.setAttribute("aria-label", open ? "Hide navigation" : "Show navigation");
    }
  }
  if (navToggle && sidebar) {
    navToggle.addEventListener("click", function () { setNav(!document.body.classList.contains("nav-open")); });
    if (backdrop) backdrop.addEventListener("click", function () { setNav(false); });
    sidebar.addEventListener("click", function (event) { if (event.target.closest("a")) setNav(false); });
    document.addEventListener("keydown", function (event) {
      if (event.key === "Escape" && document.body.classList.contains("nav-open")) { setNav(false); navToggle.focus(); }
    });
    var current = sidebar.querySelector('[aria-current="page"]');
    if (current && current.scrollIntoView) current.scrollIntoView({ block: "center" });
  }

  /* ------------------------------------------------ mobile TOC auto-close */
  var mobileToc = document.querySelector(".mobile-toc");
  if (mobileToc) {
    mobileToc.addEventListener("click", function (event) {
      if (event.target.closest("a")) mobileToc.open = false;
    });
  }

  /* --------------------------------------------- code block copy & wrap */
  document.querySelectorAll(".article pre").forEach(function (pre) {
    var wrapper = pre.closest(".code-block");
    if (!wrapper) {
      var host = pre.closest(".highlight") || pre;
      wrapper = document.createElement("div");
      wrapper.className = "code-block";
      var hdr = document.createElement("div");
      hdr.className = "code-header";
      hdr.innerHTML = '<span class="code-lang"></span>';
      host.parentNode.insertBefore(wrapper, host);
      wrapper.appendChild(hdr);
      wrapper.appendChild(host);
    }
    var header = wrapper.querySelector(".code-header");
    if (!header) return;
    var actions = document.createElement("div");
    actions.className = "code-actions";

    var wrapBtn = document.createElement("button");
    wrapBtn.type = "button";
    wrapBtn.className = "code-action";
    wrapBtn.textContent = "Wrap";
    wrapBtn.setAttribute("aria-pressed", "false");
    wrapBtn.setAttribute("aria-label", "Toggle line wrapping for this code block");
    wrapBtn.addEventListener("click", function () {
      var wrapped = wrapper.classList.toggle("is-wrapped");
      wrapBtn.setAttribute("aria-pressed", wrapped ? "true" : "false");
    });
    actions.appendChild(wrapBtn);

    var copyBtn = document.createElement("button");
    copyBtn.type = "button";
    copyBtn.className = "code-action";
    copyBtn.textContent = "Copy";
    copyBtn.setAttribute("aria-label", "Copy code to clipboard");
    copyBtn.addEventListener("click", function () {
      copyText(pre.innerText.replace(/\n$/, "")).then(function () {
        copyBtn.textContent = "Copied";
        copyBtn.classList.add("copied");
        announce("Code copied to clipboard");
        setTimeout(function () { copyBtn.textContent = "Copy"; copyBtn.classList.remove("copied"); }, 1600);
      });
    });
    actions.appendChild(copyBtn);
    header.appendChild(actions);
  });

  /* ----------------------------------------------------- tables fallback */
  document.querySelectorAll(".article table").forEach(function (table) {
    if (table.parentElement.classList.contains("table-wrap")) return;
    var wrap = document.createElement("div");
    wrap.className = "table-wrap";
    table.parentNode.insertBefore(wrap, table);
    wrap.appendChild(table);
  });

  /* --------------------------------------- details expand / collapse all */
  var articleDetails = Array.prototype.slice.call(document.querySelectorAll(".article details"));
  if (articleDetails.length >= 3) {
    var toolbar = document.createElement("div");
    toolbar.className = "details-toolbar";
    var toggleAll = document.createElement("button");
    toggleAll.type = "button";
    toggleAll.className = "details-toggle-all";
    function syncDetailsLabel() {
      var allOpen = articleDetails.every(function (d) { return d.open; });
      toggleAll.textContent = allOpen ? "Collapse all reference sections" : "Expand all reference sections";
      toggleAll.setAttribute("aria-expanded", allOpen ? "true" : "false");
    }
    syncDetailsLabel();
    toggleAll.addEventListener("click", function () {
      var open = !articleDetails.every(function (d) { return d.open; });
      articleDetails.forEach(function (d) { d.open = open; });
      syncDetailsLabel();
    });
    articleDetails.forEach(function (d) { d.addEventListener("toggle", syncDetailsLabel); });
    toolbar.appendChild(toggleAll);
    articleDetails[0].parentNode.insertBefore(toolbar, articleDetails[0]);
  }

  /* --------------------------------------- heading anchor copy feedback */
  document.querySelectorAll(".article a.anchor").forEach(function (anchor) {
    anchor.addEventListener("click", function () {
      var url = window.location.href.split("#")[0] + anchor.getAttribute("href");
      copyText(url).then(function () {
        anchor.classList.add("copied");
        setTimeout(function () { anchor.classList.remove("copied"); }, 1200);
      }).catch(function () {});
    });
  });

  /* ------------------------------------------ ScrollSpy, progress & top */
  var tocNav = document.querySelector(".toc");
  var tocLinks = Array.prototype.slice.call(document.querySelectorAll(".toc a"));
  var tocMap = [];
  tocLinks.forEach(function (link) {
    var id = decodeURIComponent(link.hash.slice(1));
    var heading = document.getElementById(id);
    if (heading) tocMap.push({ link: link, heading: heading });
  });
  var progressBar = document.getElementById("read-progress");
  var backToTop = document.getElementById("back-to-top");
  var lastActiveLink = null;
  var scrollTicking = false;

  function updateOnScroll() {
    scrollTicking = false;
    var scrollTop = window.scrollY || document.documentElement.scrollTop || 0;
    var maxScroll = Math.max(1, document.documentElement.scrollHeight - window.innerHeight);

    if (progressBar) {
      var ratio = Math.min(1, Math.max(0, scrollTop / maxScroll));
      progressBar.style.transform = "scaleX(" + ratio.toFixed(4) + ")";
    }
    if (backToTop) {
      backToTop.hidden = scrollTop < 480;
    }
    if (tocMap.length) {
      var active = tocMap[0];
      var offset = 96;
      if (scrollTop + window.innerHeight >= document.documentElement.scrollHeight - 24) {
        active = tocMap[tocMap.length - 1];
      } else {
        for (var i = 0; i < tocMap.length; i++) {
          if (tocMap[i].heading.getBoundingClientRect().top <= offset) {
            active = tocMap[i];
          } else {
            break;
          }
        }
      }
      if (active && active.link !== lastActiveLink) {
        if (lastActiveLink) lastActiveLink.classList.remove("active");
        active.link.classList.add("active");
        lastActiveLink = active.link;
        if (tocNav && !active.link.closest("li[hidden]")) {
          var navRect = tocNav.getBoundingClientRect();
          var linkRect = active.link.getBoundingClientRect();
          if (linkRect.top < navRect.top + 48 || linkRect.bottom > navRect.bottom - 24) {
            active.link.scrollIntoView({ block: "nearest" });
          }
        }
      }
    }
  }

  window.addEventListener("scroll", function () {
    if (!scrollTicking) {
      scrollTicking = true;
      window.requestAnimationFrame(updateOnScroll);
    }
  }, { passive: true });
  window.addEventListener("resize", updateOnScroll, { passive: true });
  updateOnScroll();

  if (backToTop) {
    backToTop.addEventListener("click", function () {
      window.scrollTo({ top: 0, behavior: window.matchMedia("(prefers-reduced-motion: reduce)").matches ? "auto" : "smooth" });
      var main = document.getElementById("content");
      if (main) main.focus({ preventScroll: true });
    });
  }

  /* --------------------------------------------------- TOC quick filter */
  var tocFilter = document.getElementById("toc-filter");
  var tocEmpty = document.querySelector(".toc-empty");
  if (tocFilter && tocNav) {
    var tocItems = Array.prototype.slice.call(tocNav.querySelectorAll(".toc-list li"));
    function filterToc() {
      var q = tocFilter.value.trim().toLowerCase();
      var visibleCount = 0;
      tocItems.forEach(function (li) {
        if (!q) {
          li.hidden = false;
          visibleCount++;
          return;
        }
        var text = li.textContent.toLowerCase();
        var match = text.indexOf(q) >= 0;
        li.hidden = !match;
        if (match) visibleCount++;
      });
      if (tocEmpty) tocEmpty.hidden = visibleCount > 0;
    }
    tocFilter.addEventListener("input", filterToc);
    tocFilter.addEventListener("keydown", function (event) {
      if (event.key === "Escape") { tocFilter.value = ""; filterToc(); tocFilter.blur(); }
    });
  }

  /* ---------------------------------------------------------------- search */
  var searchWrap = document.querySelector(".search");
  var input = document.getElementById("search-input");
  var clearButton = document.getElementById("search-clear");
  var results = document.getElementById("search-results");
  var index = window.SLOPSTUDIO_SEARCH || [];
  var siteRoot = (document.querySelector('link[rel="stylesheet"]').getAttribute("href") || "").replace(/assets\/style\.css$/, "");
  var selected = -1;

  function escapeHtml(text) {
    return text.replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; });
  }
  function highlight(text, terms) {
    var html = escapeHtml(text);
    terms.forEach(function (term) {
      if (term.length < 2) return;
      html = html.replace(new RegExp("(" + term.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + ")", "gi"), "<mark>$1</mark>");
    });
    return html;
  }
  function snippet(text, terms) {
    var lower = text.toLowerCase();
    var at = -1;
    terms.some(function (term) { at = lower.indexOf(term); return at >= 0; });
    var start = Math.max(0, at - 55);
    var piece = text.slice(start, start + 170);
    return (start > 0 ? "…" : "") + piece + (start + 170 < text.length ? "…" : "");
  }
  function search(query) {
    var clean = query.trim().toLowerCase();
    var terms = clean.split(/\s+/).filter(Boolean);
    if (!terms.length) return { total: 0, items: [] };
    var scored = [];
    index.forEach(function (entry) {
      var title = entry.h.toLowerCase();
      var page = entry.t.toLowerCase();
      var body = entry.x.toLowerCase();
      var score = 0;
      for (var i = 0; i < terms.length; i++) {
        var term = terms[i];
        var inTitle = title.indexOf(term) >= 0;
        var inPage = page.indexOf(term) >= 0;
        var inBody = body.indexOf(term) >= 0;
        if (!inTitle && !inPage && !inBody) return;
        score += (inTitle ? 12 : 0) + (inPage ? 5 : 0) + (inBody ? 1 : 0);
        if (title.indexOf(term) === 0) score += 5;
      }
      if (title === clean) score += 24;
      else if (title.indexOf(clean) >= 0) score += 10;
      else if (body.indexOf(clean) >= 0 && terms.length > 1) score += 6;
      scored.push({ entry: entry, score: score });
    });
    scored.sort(function (a, b) { return b.score - a.score; });
    return {
      total: scored.length,
      items: scored.slice(0, 14).map(function (item) { return { entry: item.entry, terms: terms }; }),
    };
  }
  function syncClearButton() {
    var hasValue = !!(input && input.value.length);
    if (clearButton) clearButton.hidden = !hasValue;
    if (searchWrap) searchWrap.classList.toggle("has-value", hasValue);
  }
  function render(query) {
    syncClearButton();
    var found = search(query);
    selected = -1;
    if (!query.trim()) { close(); return; }
    if (!found.items.length) {
      results.innerHTML = '<li class="empty" role="option" aria-disabled="true">No results for “' + escapeHtml(query.trim()) + '”</li>';
    } else {
      var countText = found.total === 1 ? "1 result" : (found.total > found.items.length ? "Showing " + found.items.length + " of " + found.total + " results" : found.total + " results");
      var header = '<li class="search-meta" role="presentation"><span>' + countText + '</span><span>↑↓ to move · Enter to open</span></li>';
      results.innerHTML = header + found.items.map(function (item, i) {
        var e = item.entry;
        var heading = e.h === e.t ? e.t : e.h;
        var badge = e.h === e.t ? (e.s ? '<span class="result-page">' + escapeHtml(e.s) + "</span>" : "")
          : '<span class="result-page">' + escapeHtml(e.t) + "</span>";
        return '<li role="none"><a role="option" id="result-' + i + '" aria-selected="false" href="' + siteRoot + e.u + '">' +
          '<span class="result-head"><span class="result-title">' + highlight(heading, item.terms) + "</span>" + badge + "</span>" +
          '<span class="result-snippet">' + highlight(snippet(e.x, item.terms), item.terms) + "</span></a></li>";
      }).join("");
    }
    results.hidden = false;
    input.setAttribute("aria-expanded", "true");
  }
  function close() {
    results.hidden = true;
    results.innerHTML = "";
    input.setAttribute("aria-expanded", "false");
    input.removeAttribute("aria-activedescendant");
  }
  function move(step) {
    var options = results.querySelectorAll('a[role="option"]');
    if (!options.length) return;
    if (selected >= 0) options[selected].setAttribute("aria-selected", "false");
    selected = (selected + step + options.length) % options.length;
    options[selected].setAttribute("aria-selected", "true");
    input.setAttribute("aria-activedescendant", options[selected].id);
    options[selected].scrollIntoView({ block: "nearest" });
  }
  if (input && results) {
    syncClearButton();
    input.addEventListener("input", function () { render(input.value); });
    if (clearButton) {
      clearButton.addEventListener("click", function () {
        input.value = "";
        syncClearButton();
        close();
        input.focus();
      });
    }
    input.addEventListener("keydown", function (event) {
      if (event.key === "ArrowDown") { event.preventDefault(); move(1); }
      else if (event.key === "ArrowUp") { event.preventDefault(); move(-1); }
      else if (event.key === "Enter") {
        var options = results.querySelectorAll('a[role="option"]');
        var target = options[selected >= 0 ? selected : 0];
        if (target) { event.preventDefault(); window.location.href = target.href; }
      } else if (event.key === "Escape") { input.value = ""; syncClearButton(); close(); input.blur(); }
    });
    input.addEventListener("blur", function () {
      setTimeout(function () {
        if (!results.contains(document.activeElement) && document.activeElement !== clearButton) close();
      }, 150);
    });
    document.addEventListener("keydown", function (event) {
      var typing = /^(input|textarea|select)$/i.test(document.activeElement.tagName) || document.activeElement.isContentEditable;
      if (event.key === "/" && !typing) { event.preventDefault(); input.focus(); input.select(); }
    });
  }
})();
