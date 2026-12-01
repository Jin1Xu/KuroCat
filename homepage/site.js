/* KuroCat homepage behaviour.
   One live black cat (pet/web-pet.js) rides a fixed layer: scrolling scrubs it between a pose per
   section and each section makes it act out one feature. Everything is readable without this file. */
(function () {
  'use strict';

  var T = window.KURO_I18N || {};
  var BASE = typeof window.KUROCAT_ASSET_BASE === 'string' ? window.KUROCAT_ASSET_BASE : '';
  var root = document.documentElement;
  var isZh = (root.lang || '').toLowerCase().indexOf('zh') === 0;
  var reduceMotion = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  var smallMQ = window.matchMedia('(max-width: 819px), (max-aspect-ratio: 4/5)');
  var $ = function (sel, el) { return (el || document).querySelector(sel); };
  var $$ = function (sel, el) { return Array.prototype.slice.call((el || document).querySelectorAll(sel)); };
  var pet = function () { return window.KuroWebPet || null; };
  var clamp = function (v, a, b) { return v < a ? a : (v > b ? b : v); };
  var easeInOutCubic = function (t) { return t < .5 ? 4 * t * t * t : 1 - Math.pow(-2 * t + 2, 3) / 2; };
  var easeOutCubic = function (t) { return 1 - Math.pow(1 - t, 3); };

  function store(key, value) {
    try {
      if (value === undefined) return JSON.parse(localStorage.getItem(key));
      localStorage.setItem(key, JSON.stringify(value));
    } catch (e) { return null; }
    return null;
  }

  /* ---------- Toast ---------- */
  var toastEl = $('#toast');
  var toastTimer = 0;
  function toast(msg) {
    if (!toastEl) return;
    toastEl.textContent = msg;
    toastEl.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(function () { toastEl.classList.remove('show'); }, 1900);
  }

  /* ---------- OS: download columns, hero chips and the hero CTA ---------- */
  function detectOS() {
    var p = ((navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || '').toLowerCase();
    var ua = navigator.userAgent.toLowerCase();
    if (/iphone|ipad|ipod|android/.test(ua)) return null;
    if (p.indexOf('mac') > -1 || /mac os x/.test(ua)) return 'mac';
    if (p.indexOf('win') > -1 || /windows/.test(ua)) return 'win';
    if (p.indexOf('linux') > -1 || /linux|x11|cros/.test(ua)) return 'linux';
    return null;
  }
  var os = detectOS();
  if (os) {
    var col = $('.dl-col[data-os="' + os + '"]');
    if (col) {
      col.classList.add('is-detected');
      col.setAttribute('data-yours', T.your_os || '');
    }
  }

  var cta = $('#heroCta');
  var ctaLabel = $('#heroCtaLabel');
  function pickOS(name) {
    $$('.oschips .chip').forEach(function (c) { c.setAttribute('aria-checked', c.getAttribute('data-os') === name ? 'true' : 'false'); });
    if (!cta) return;
    var href = name && cta.getAttribute('data-href-' + name);
    cta.setAttribute('href', href || '#download');
    if (ctaLabel && name && T.dl_for && T['os_' + name]) ctaLabel.textContent = T.dl_for.replace('{os}', T['os_' + name]);
  }
  $$('.oschips .chip').forEach(function (c) {
    c.addEventListener('click', function () { pickOS(c.getAttribute('data-os')); });
  });
  pickOS(os);

  $$('.arch').forEach(function (group) {
    var colEl = group.closest('.dl-col');
    group.addEventListener('click', function (e) {
      var btn = e.target.closest('button[data-arch]');
      if (!btn) return;
      var arch = btn.getAttribute('data-arch');
      $$('button[data-arch]', group).forEach(function (b) { b.setAttribute('aria-selected', b === btn ? 'true' : 'false'); });
      $$('[data-arch-panel]', colEl).forEach(function (p) { p.hidden = p.getAttribute('data-arch-panel') !== arch; });
    });
  });
  if (/aarch64|arm64|armv8/i.test(navigator.userAgent)) {
    var armBtn = $('button[data-arch="arm"]');
    if (armBtn) armBtn.click();
  }

  /* ---------- Copy SHA-256 ---------- */
  function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) return navigator.clipboard.writeText(text);
    return new Promise(function (resolve, reject) {
      var ta = document.createElement('textarea');
      ta.value = text; ta.setAttribute('readonly', ''); ta.style.position = 'fixed'; ta.style.opacity = '0';
      document.body.appendChild(ta); ta.select();
      var ok = false;
      try { ok = document.execCommand('copy'); } catch (err) { ok = false; }
      document.body.removeChild(ta);
      if (ok) resolve(); else reject(new Error('copy failed'));
    });
  }
  document.addEventListener('click', function (e) {
    var btn = e.target.closest('.copy[data-copy]');
    if (!btn) return;
    copyText(btn.getAttribute('data-copy')).then(function () {
      btn.classList.add('done');
      setTimeout(function () { btn.classList.remove('done'); }, 1600);
      toast(T.copied || 'Copied');
    }, function () { toast(T.copy_fail || 'Copy failed'); });
  });

  /* ---------- Reward dialog ---------- */
  var dlg = $('#rewardDialog');
  var rewardButtons = $$('[data-open-reward]');
  rewardButtons.forEach(function (button) {
    button.addEventListener('click', function () {
      if (dlg && typeof dlg.showModal === 'function') dlg.showModal();
      else window.open(BASE + 'assets/kurocat_reward.png', '_blank', 'noopener');
    });
  });
  if (dlg) {
    $('#closeRewardBtn').addEventListener('click', function () { dlg.close(); });
    dlg.addEventListener('click', function (e) { if (e.target === dlg) dlg.close(); });
  }

  /* ---------- GitHub stars (badge on the nav circle) ---------- */
  function fmtCount(n) {
    if (typeof n !== 'number') return null;
    return n >= 1000 ? (n / 1000).toFixed(n >= 10000 ? 0 : 1).replace(/\.0$/, '') + 'k' : String(n);
  }
  function paintRepo(data) {
    var s = data && fmtCount(data.stars);
    if (!s) return;
    $$('[data-gh-stars]').forEach(function (el) { el.textContent = s; el.hidden = false; });
  }
  var cached = store('kuro-gh');
  if (cached) paintRepo(cached);
  if ((!cached || !cached.t || Date.now() - cached.t > 36e5) && window.fetch) {
    fetch('https://api.github.com/repos/chanke17/KuroCat', { headers: { Accept: 'application/vnd.github+json' } })
      .then(function (r) { return r.ok ? r.json() : null; })
      .then(function (j) {
        if (!j || typeof j.stargazers_count !== 'number') return;
        var data = { stars: j.stargazers_count, forks: j.forks_count, t: Date.now() };
        store('kuro-gh', data);
        paintRepo(data);
      })
      .catch(function () { /* the badge stays hidden */ });
  }

  /* ---------- Skins: thumbs are handled by web-pet; arrows and the name follow ---------- */
  var skinNameEl = $('#skinName');
  window.addEventListener('kuro:skin', function (e) {
    var d = e.detail || {};
    if (skinNameEl) skinNameEl.textContent = (isZh ? d.labelZh : d.labelEn) || skinNameEl.textContent;
  });
  var prevBtn = $('#skinPrev');
  var nextBtn = $('#skinNext');
  if (prevBtn) prevBtn.addEventListener('click', function () { var p = pet(); if (p) p.nextSkin(-1); });
  if (nextBtn) nextBtn.addEventListener('click', function () { var p = pet(); if (p) p.nextSkin(1); });

  /* ---------- Floating keycaps: press one and the cat taps a key ---------- */
  function flashCap(cap) {
    cap.classList.add('is-down');
    setTimeout(function () { cap.classList.remove('is-down'); }, 140);
  }
  $$('[data-tap]').forEach(function (cap) {
    cap.addEventListener('click', function () {
      var p = pet();
      if (p) p.tapKeys(1);
      flashCap(cap);
    });
  });
  var CAP_FOR_KEY = { Escape: '.kc4', Enter: '.kc3', F1: '.kc2', Fn: '.kc1' };
  window.addEventListener('keydown', function (e) {
    var sel = CAP_FOR_KEY[e.key];
    var cap = sel && $(sel);
    if (cap) flashCap(cap);
  });

  /* ---------- Drag handle: turns the cat's head ---------- */
  var handle = $('#handle');
  if (handle) {
    var hx = null;
    var yaw = 0;
    handle.addEventListener('pointerdown', function (e) {
      hx = e.clientX;
      handle.setPointerCapture(e.pointerId);
    });
    handle.addEventListener('pointermove', function (e) {
      if (hx === null) return;
      yaw = clamp(yaw + (e.clientX - hx) * 0.008, -1, 1);
      hx = e.clientX;
      var p = pet();
      if (p) p.look(yaw, 0.05);
      e.stopPropagation();
    });
    var endDrag = function () { hx = null; };
    handle.addEventListener('pointerup', endDrag);
    handle.addEventListener('pointercancel', endDrag);
    handle.addEventListener('keydown', function (e) {
      if (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') return;
      e.preventDefault();
      yaw = clamp(yaw + (e.key === 'ArrowLeft' ? -0.25 : 0.25), -1, 1);
      var p = pet();
      if (p) p.look(yaw, 0.05);
    });
  }

  /* ---------- Story steps: each section makes the cat act ---------- */
  var stepTimers = [];
  var activeStep = null;
  var tryUntil = 0;
  function clearStepTimers() {
    stepTimers.forEach(function (id) {
      if (id && typeof id.cleanup === 'function') { id.cleanup(); return; }
      clearTimeout(id); clearInterval(id);
    });
    stepTimers = [];
    var p = pet();
    if (p) p.releaseKeys();
  }
  function later(fn, ms) { stepTimers.push(setTimeout(fn, ms)); }
  function every(fn, ms) { stepTimers.push(setInterval(fn, ms)); }

  function runStep(name) {
    var p = pet();
    if (!p) return;
    if (name === 'type') {
      var cycle = function () {
        p.setPose('typing');
        later(function () { p.setPose('idle'); p.holdKeys(['KeyA', 'KeyS', 'KeyD']); }, 1800);
        later(function () { p.holdKeys(['KeyA', 'KeyS', 'KeyD', 'KeyF']); }, 3300);
        later(function () { p.releaseKeys(); }, 5000);
      };
      cycle();
      every(cycle, 5600);
    } else if (name === 'hunt') {
      // A darting synthetic cursor keeps the crouch, round pupils and quick tail visible;
      // a real mouse takes over as soon as it moves.
      p.setPose('idle');
      var t0 = performance.now();
      var userMoved = 0;
      var onMove = function () { userMoved = performance.now(); };
      window.addEventListener('pointermove', onMove, { passive: true });
      stepTimers.push({ cleanup: function () { window.removeEventListener('pointermove', onMove); } });
      every(function () {
        var t = (performance.now() - t0) / 1000;
        if (t % 4.4 < 1.8) p.hunt(.9);
        if (performance.now() - userMoved > 1500) p.look(Math.sin(t * 5.1) * 0.85, Math.sin(t * 3.3 + 1) * 0.45 + 0.15);
      }, 60);
    } else if (name === 'pet') {
      var petCycle = function () {
        p.setPose('petHead');
        later(function () { p.setPose('drag'); }, 2600);
        later(function () { p.setPose('sleep'); }, 5000);
      };
      petCycle();
      every(petCycle, 8400);
    } else if (name === 'modes') {
      showMode(MODES[modeIndex], true);
      if (!modeUserPicked) every(function () { showMode(MODES[(modeIndex + 1) % MODES.length], true); }, 5200);
    } else if (name === 'obs') {
      p.setPose('typing');
    } else {
      p.setPose('idle');
    }
  }
  /* Gamepad / tablet / headphones: a soft hop hides the prop swap, so the change reads as one motion */
  var MODES = ['gamepad', 'tablet', 'music'];
  var modeIndex = 0;
  var modeUserPicked = false;
  var mount = $('#petHomeMount');
  var modeLine = $('#modeLine');
  function showMode(name, animate) {
    var p = pet();
    if (!p) return;
    modeIndex = Math.max(0, MODES.indexOf(name));
    $$('.mode').forEach(function (b) { b.setAttribute('aria-checked', b.getAttribute('data-mode') === name ? 'true' : 'false'); });
    if (modeLine && T['mode_' + name + '_d']) modeLine.textContent = T['mode_' + name + '_d'];
    if (!animate || reduceMotion || !mount || !mount.animate) { p.setPose(name); return; }
    mount.animate([
      { transform: 'translateY(0) scale(1, 1)', easing: 'cubic-bezier(.5, 0, .75, 0)' },
      { transform: 'translateY(3%) scale(1.04, .9)', offset: .28, easing: 'cubic-bezier(.22, 1, .36, 1)' },
      { transform: 'translateY(-7%) scale(.96, 1.05)', offset: .58, easing: 'cubic-bezier(.5, 0, .5, 1)' },
      { transform: 'translateY(0) scale(1, 1)' }
    ], { duration: 620 });
    setTimeout(function () { p.setPose(name); }, 250);
  }
  $$('.mode').forEach(function (b) {
    b.addEventListener('click', function () {
      modeUserPicked = true;
      showMode(b.getAttribute('data-mode'), true);
    });
  });

  function setStep(name) {
    if (name === activeStep) return;
    activeStep = name;
    clearStepTimers();
    if (performance.now() < tryUntil) return;
    runStep(name);
  }

  var tryBtn = $('#tryBtn');
  if (tryBtn) {
    tryBtn.addEventListener('click', function () {
      var p = pet();
      if (!p) return;
      clearStepTimers();
      tryUntil = performance.now() + 4000;
      p.setPose('typing');
      toast(T.cap_type || '');
      setTimeout(function () {
        tryUntil = 0;
        var s = activeStep;
        activeStep = null;
        setStep(s);
      }, 4000);
    });
  }

  /* ---------- The cat's scroll-scrubbed poses ---------- */
  // x, y: centre as a fraction of the viewport; h: height as a fraction of viewport height; roll in degrees.
  var POSES = {
    big: [
      { x: .50, y: .50, h: .58, r: 0 },    // hero
      { x: .71, y: .56, h: .80, r: 3 },    // typing, copy on the left
      { x: .29, y: .53, h: .70, r: -4 },   // hunting, copy on the right
      { x: .71, y: .57, h: .74, r: 5 },    // petting
      { x: .29, y: .55, h: .72, r: -3 },   // gamepad / tablet / headphones
      { x: .72, y: .54, h: .60, r: 0 }     // OBS, on the green screen
    ],
    small: [
      { x: .58, y: .43, h: .30, r: 0 },
      { x: .52, y: .73, h: .34, r: 3 },
      { x: .48, y: .73, h: .33, r: -3 },
      { x: .52, y: .74, h: .34, r: 4 },
      { x: .50, y: .75, h: .33, r: -2 },
      { x: .50, y: .76, h: .30, r: 0 }
    ]
  };
  var STEPS = ['idle', 'type', 'hunt', 'pet', 'modes', 'obs'];
  var layer = $('#catLayer');
  var place = $('#catPlace');
  var scenes = $$('.scene');
  var BOX_W = 900, BOX_H = 800;
  var tops = [];
  function measure() {
    tops = scenes.map(function (s) { return s.getBoundingClientRect().top + window.scrollY; });
  }
  measure();
  window.addEventListener('resize', measure);
  window.addEventListener('load', measure);
  if (document.fonts && document.fonts.ready) document.fonts.ready.then(measure);

  function targetPose() {
    var poses = smallMQ.matches ? POSES.small : POSES.big;
    var y = window.scrollY;
    var n = tops.length;
    var i = 0;
    while (i < n - 2 && y >= tops[i + 1]) i++;
    var u = clamp((y - tops[i]) / Math.max(1, tops[i + 1] - tops[i]), 0, 1);
    var k = reduceMotion ? (u > .5 ? 1 : 0) : easeInOutCubic(clamp((u - .04) / .68, 0, 1));
    var a = poses[i], b = poses[i + 1];
    var pose = {
      x: a.x + (b.x - a.x) * k,
      y: a.y + (b.y - a.y) * k,
      h: a.h + (b.h - a.h) * k,
      r: a.r + (b.r - a.r) * k
    };
    if (y > tops[n - 1]) pose.y -= (y - tops[n - 1]) / window.innerHeight;
    var stepIndex = k > .5 ? i + 1 : i;
    if (y > tops[n - 1] + window.innerHeight * .6) stepIndex = -1;
    return { pose: pose, step: stepIndex };
  }

  var shown = null;
  var introStart = 0;          // when the cat starts rising (0 = not yet)
  var lastT = performance.now();
  function applyPose(p) {
    var vw = window.innerWidth, vh = window.innerHeight;
    var s = (p.h * vh) / BOX_H;
    var tx = p.x * vw - BOX_W / 2;
    var ty = p.y * vh - BOX_H / 2;
    place.style.transform = 'translate3d(' + tx.toFixed(1) + 'px,' + ty.toFixed(1) + 'px,0) scale(' + s.toFixed(4) + ') rotate(' + p.r.toFixed(2) + 'deg)';
    var gone = p.y + p.h / 2 < -0.05 || p.y - p.h / 2 > 1.05;
    if (layer.classList.contains('is-gone') !== gone) layer.classList.toggle('is-gone', gone);
  }

  /* ---------- Ribbon marquee ---------- */
  var ribbonText = $('#ribbonText');
  var phraseLen = 0;
  var ribbonOffset = 0;
  function measureRibbon() {
    try { phraseLen = ribbonText.getComputedTextLength() / 5; } catch (e) { phraseLen = 0; }
  }
  if (ribbonText) {
    if (document.fonts && document.fonts.ready) document.fonts.ready.then(measureRibbon); else measureRibbon();
  }

  /* ---------- Skin wall: columns stream in alternating directions ---------- */
  var wallView = $('#wallView');
  var wallGrid = $('#wallGrid');
  var wallCols = [];
  var wallOn = false;
  var lastScrollY = window.scrollY;
  var scrollBoost = 0;
  function colCount() {
    var w = wallView.clientWidth;
    return w >= 1280 ? 6 : w >= 1000 ? 5 : w >= 760 ? 4 : w >= 520 ? 3 : 2;
  }
  function buildWall() {
    if (!wallGrid || reduceMotion) {
      if (wallView) wallView.classList.add('is-static');
      return;
    }
    var cards = $$('.card', wallGrid).filter(function (c) { return !c.hasAttribute('data-clone'); });
    var n = colCount();
    wallGrid.innerHTML = '';
    wallGrid.classList.add('is-cols');
    wallGrid.style.setProperty('--cols', n);
    var heights = [];
    wallCols = [];
    for (var c = 0; c < n; c++) {
      var colEl = document.createElement('div');
      colEl.className = 'wall-col';
      wallGrid.appendChild(colEl);
      heights.push(0);
      wallCols.push({ el: colEl, offset: 0, speed: (c % 2 ? -1 : 1) * (16 + (c * 7) % 13), paused: false, half: 0 });
    }
    cards.forEach(function (card) {
      var img = $('img', card);
      var ratio = img ? (img.getAttribute('height') / img.getAttribute('width')) : 1;
      var c = heights.indexOf(Math.min.apply(null, heights));
      wallCols[c].el.appendChild(card);
      heights[c] += ratio + .35;
    });
    // Each column gets a second copy of itself so the loop never shows a gap.
    wallCols.forEach(function (col) {
      Array.prototype.slice.call(col.el.children).forEach(function (card) {
        var clone = card.cloneNode(true);
        clone.setAttribute('data-clone', '');
        clone.setAttribute('aria-hidden', 'true');
        var a = $('a', clone);
        if (a) a.setAttribute('tabindex', '-1');
        col.el.appendChild(clone);
      });
      col.el.addEventListener('pointerenter', function () { col.paused = true; });
      col.el.addEventListener('pointerleave', function () { col.paused = false; });
      col.offset = Math.random() * 400;
    });
    measureWall();
  }
  function measureWall() {
    wallCols.forEach(function (col) { col.half = col.el.scrollHeight / 2; });
  }
  function stepWall(dt) {
    var focused = wallView.contains(document.activeElement);
    wallCols.forEach(function (col) {
      if (!col.half) return;
      var v = col.paused || focused ? 0 : col.speed * (1 + scrollBoost);
      col.offset = (col.offset + v * dt) % col.half;
      if (col.offset < 0) col.offset += col.half;
      col.el.style.transform = 'translate3d(0,' + (-col.offset).toFixed(1) + 'px,0)';
    });
  }
  if (wallView) {
    buildWall();
    window.addEventListener('load', measureWall);
    var lastCols = colCount();
    window.addEventListener('resize', function () {
      if (reduceMotion) return;
      var n = colCount();
      if (n !== lastCols) { lastCols = n; buildWall(); } else measureWall();
    });
    $$('img', wallView).forEach(function (img) { if (!img.complete) img.addEventListener('load', measureWall, { once: true }); });
    if ('IntersectionObserver' in window) {
      new IntersectionObserver(function (entries) { wallOn = entries[0].isIntersecting; }).observe(wallView);
    } else wallOn = true;
  }

  /* ---------- Section copy reveals ---------- */
  if (!reduceMotion && 'IntersectionObserver' in window) {
    root.classList.add('reveal');
    var io = new IntersectionObserver(function (entries) {
      entries.forEach(function (en) {
        if (en.isIntersecting) { en.target.classList.add('in'); io.unobserve(en.target); }
      });
    }, { threshold: .45 });
    $$('.story').forEach(function (el) { io.observe(el); });
  }

  /* ---------- Opening ---------- */
  var hero = $('#top');
  var introDone = false;
  function startIntro() {
    if (introDone) return;
    introDone = true;
    if (reduceMotion) {
      root.classList.remove('intro');
      if (hero) hero.classList.remove('stagefade');
      return;
    }
    if (hero && hero.animate) {
      hero.animate(
        [{ opacity: 0, filter: 'blur(24px)' }, { opacity: 1, filter: 'blur(0px)' }],
        { duration: 480, easing: 'ease-out', fill: 'forwards' }
      ).finished.then(function () {
        hero.classList.remove('stagefade');
        hero.getAnimations().forEach(function (a) { a.cancel(); });
      });
    }
    root.classList.add('intro-run');
    requestAnimationFrame(function () { root.classList.remove('intro'); });
    introStart = performance.now() + 300;
    setTimeout(function () { root.classList.remove('intro-run'); }, 2200);
  }
  if (pet()) startIntro();
  else window.addEventListener('kuro:ready', startIntro, { once: true });
  setTimeout(startIntro, 1500);

  /* ---------- One frame loop ---------- */
  function frame(now) {
    var dt = Math.min(.05, (now - lastT) / 1000);
    lastT = now;
    var t = targetPose();

    if (!shown) shown = { x: t.pose.x, y: t.pose.y, h: t.pose.h, r: t.pose.r };
    var damp = reduceMotion ? 1 : 1 - Math.exp(-dt * 7.5);
    shown.x += (t.pose.x - shown.x) * damp;
    shown.y += (t.pose.y - shown.y) * damp;
    shown.h += (t.pose.h - shown.h) * damp;
    shown.r += (t.pose.r - shown.r) * damp;

    var out = shown;
    if (!reduceMotion) {
      var rise = introStart ? clamp((now - introStart) / 750, 0, 1) : 0;
      if (rise < 1) out = { x: shown.x, y: shown.y + .95 * (1 - easeOutCubic(rise)), h: shown.h, r: shown.r };
    }
    if (place) applyPose(out);
    setStep(t.step < 0 ? null : STEPS[t.step]);

    var y = window.scrollY;
    scrollBoost += (Math.min(6, Math.abs(y - lastScrollY) / Math.max(dt, .001) / 400) - scrollBoost) * (1 - Math.exp(-dt * 4));
    lastScrollY = y;

    if (ribbonText && phraseLen && !reduceMotion) {
      ribbonOffset = (ribbonOffset - 70 * dt) % phraseLen;
      ribbonText.setAttribute('startOffset', ribbonOffset.toFixed(1));
    }
    if (wallOn && wallCols.length) stepWall(dt);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
