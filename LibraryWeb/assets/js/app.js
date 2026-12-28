/* 校园图书馆 · 前端交互（演示数据，后续可替换为 C++ 服务端的 JSON 接口） */
(function () {
  "use strict";

  const STORE_KEY = "campus-library-state-v1";
  const $ = (sel, root) => (root || document).querySelector(sel);
  const $$ = (sel, root) => Array.from((root || document).querySelectorAll(sel));

  const pad = (n) => String(n).padStart(2, "0");
  const today = () => {
    const d = new Date();
    return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`;
  };
  const addDays = (iso, days) => {
    const d = new Date(iso + "T00:00:00");
    d.setDate(d.getDate() + days);
    return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`;
  };
  const daysLeft = (iso) => {
    const a = new Date(today() + "T00:00:00").getTime();
    const b = new Date(iso + "T00:00:00").getTime();
    return Math.round((b - a) / 86400000);
  };
  const esc = (s) =>
    String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));

  /* ---------------- 状态 ---------------- */

  function load() {
    try {
      const raw = localStorage.getItem(STORE_KEY);
      if (raw) return JSON.parse(raw);
    } catch (e) { /* ignore */ }
    const init = { loans: JSON.parse(JSON.stringify(INITIAL_LOANS)), holds: JSON.parse(JSON.stringify(INITIAL_HOLDS)), seq: 100 };
    save(init);
    return init;
  }
  function save(state) {
    try { localStorage.setItem(STORE_KEY, JSON.stringify(state)); } catch (e) { /* ignore */ }
  }

  const state = load();
  const SERVER = { online: false, user: null, favorites: new Set(), meType: "", version: 0, trackedSearch: "", trackedBook: 0 };
  const bookById = (id) => BOOKS.find((b) => b.id === Number(id));
  const readerById = (id) => READERS.find((r) => r.id === Number(id));
  const categoryOf = (b) => b.category || (
    !b.cls ? "综合" :
    b.cls.startsWith("TP") ? "计算机" :
    b.cls.startsWith("I") ? "文学" :
    b.cls.startsWith("K") ? "历史" :
    b.cls.startsWith("C") ? "社会科学" :
    b.cls.startsWith("F") ? "经济" : "综合");
  const currentReader = () => {
    if (SERVER.online && SERVER.user) {
      const me = READERS.find((r) => r.name === SERVER.user.name);
      if (me) return me;
    }
    return READERS[0];
  };

  /* ---------------- 服务端数据接管 ---------------- */

  const ensureReader = (name) => {
    let r = READERS.find((x) => x.name === name);
    if (!r) {
      r = { id: READERS.length + 100, name: name, display: name, role: "reader", card: "—", dept: "—", active: true };
      READERS.push(r);
    }
    return r.id;
  };
  const dayOnly = (v) => (v ? String(v).slice(0, 10) : null);

  function applyServerView(view) {
    SERVER.view = view;
    if (view.version) SERVER.version = Number(view.version);
    SERVER.favorites = new Set((view.favorites || []).map(Number));
    const r = (view.rules || []).map(Number);
    if (r.length === 5 && r[0]) {
      RULES.maxBooks = r[0]; RULES.days = r[1];
      RULES.renewCount = r[2]; RULES.renewDays = r[3]; RULES.holdHours = r[4];
    }
    if (view.me && view.me[0]) {
      const m = view.me[0];
      SERVER.meType = m[1] || "";
      if (Number(m[2]) > 0) RULES.maxBooks = Number(m[2]);
      if (Number(m[3]) > 0) RULES.days = Number(m[3]);
      if (m[4] !== null && m[4] !== undefined) RULES.renewCount = Number(m[4]);
      if (Number(m[5]) > 0) RULES.renewDays = Number(m[5]);
      if (Number(m[7]) > 0) RULES.holdHours = Number(m[7]);
    }

    if (view.users) READERS.length = 0;
    (view.users || []).forEach((u) => {
      const id = Number(u[0]), name = u[1], role = u[2];
      const active = Number(u[4]) !== 0;
      const typeName = u[5] || "";
      const found = READERS.find((x) => x.name === name);
      if (found) {
        found.id = id; found.active = active; found.type = typeName; found.role = role;
      } else {
        READERS.push({ id: id, name: name, display: name, role: role, card: "—", dept: "—", active: active, type: typeName });
      }
    });

    const copiesByBook = {};
    (view.copies || []).forEach((c) => {
      const id = Number(c[0]), book = Number(c[1]), status = c[2];
      const barcode = c[3] || ("SYSU-" + String(id).padStart(4, "0"));
      const location = c[4] || "南校总馆";
      (copiesByBook[book] = copiesByBook[book] || []).push({
        id: id, barcode: barcode, location: location, status: status
      });
    });

    const dbMedia = view.media || {};
    const mapped = (view.books || []).map((b) => {
      const id = Number(b[0]), isbn = b[1], title = b[2], author = b[3];
      const local = BOOKS.find((x) => x.isbn === isbn) || {};
      const m = dbMedia[String(id)] || {};
      return {
        id: id, isbn: isbn, title: title, author: author,
        category: b[6]?.trim() || "未分类",
        publisher: b[7] || local.publisher || "—",
        year: b[8] || local.year || "",
        active: Number(b[9]) !== 0,
        cls: local.cls || "—", cover: local.cover || "cover-1",
        summary: m.intro || local.summary || "该书目暂无简介。",
        copies: copiesByBook[id] || []
      };
    });
    BOOKS.splice(0, BOOKS.length, ...mapped);

    state.loans = (view.loans || []).map((l) => ({
      id: Number(l[0]), reader: ensureReader(l[1]), book: Number(l[10]),
      copy: Number(l[3]), borrowed: dayOnly(l[4]), due: dayOnly(l[5]),
      returned: dayOnly(l[6]), renewals: Number(l[7] || 0),
      fine: Number(l[9] || 0), finePaid: Number(l[11] || 0) !== 0
    }));
    state.holds = (view.holds || []).map((h) => ({
      id: Number(h[0]), reader: ensureReader(h[1]), book: Number(h[5]),
      copy: h[3] === null || h[3] === undefined ? null : Number(h[3]),
      expires: dayOnly(h[4]), created: dayOnly(h[6]) || "—"
    }));
  }

  async function refreshServer() {
    const view = await LibraryApi.view();
    applyServerView(view);
    refresh();
  }

  const copyStatus = (copy) => {
    if (SERVER.online) return copy.status;
    const copyId = copy.id;
    const loan = state.loans.find((l) => l.copy === copyId && !l.returned);
    const hold = state.holds.find((h) => h.copy === copyId);
    if (loan) return "borrowed";
    if (hold) return "held";
    return "available";
  };
  const availableCount = (bookId) => {
    const book = bookById(bookId);
    if (!book) return 0;
    return book.copies.filter((c) => copyStatus(c) === "available").length;
  };
  const totalCopies = (bookId) => (bookById(bookId) || { copies: [] }).copies.length;
  const activeLoans = (readerId) => state.loans.filter((l) => l.reader === readerId && !l.returned);
  const historyLoans = (readerId) => state.loans.filter((l) => l.reader === readerId && l.returned);
  const holdsOf = (readerId) => state.holds.filter((h) => h.reader === readerId);
  const hasHold = (readerId, bookId) => state.holds.some((h) => h.reader === readerId && h.book === Number(bookId));
  const overdue = (loan) => !loan.returned && daysLeft(loan.due) < 0;

  /* ---------------- 操作 ---------------- */

  const ICON_BOOK = `<svg viewBox="0 0 48 48" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round" stroke-linecap="round">
      <path d="M24 13.2c-5-3.7-11.2-4.3-16-2.5v23c4.8-1.8 11-1.2 16 2.5 5-3.7 11.2-4.3 16-2.5v-23c-4.8-1.8-11-1.2-16 2.5z"/>
      <path d="M24 13.2v23"/>
    </svg>`;

  /* 统一的空状态：图标 + 主文案 + 说明 + 可选操作 */
  function emptyState(title, hint, actionHTML) {
    return `<div class="empty-state">
      <span class="es-icon" aria-hidden="true">${ICON_BOOK}</span>
      <p class="es-title">${esc(title)}</p>
      ${hint ? `<p class="es-hint">${hint}</p>` : ""}
      ${actionHTML ? `<div class="es-action">${actionHTML}</div>` : ""}
    </div>`;
  }

  /* 骨架屏：仅在请求超过 220ms 时出现，避免快速响应时闪烁 */
  function skeletonList(count) {
    let html = "";
    for (let i = 0; i < count; i++) {
      html += `<div class="skeleton-card" aria-hidden="true">
        <span class="skeleton s-cover"></span>
        <span class="s-lines">
          <span class="skeleton s-line w60"></span>
          <span class="skeleton s-line w40"></span>
          <span class="skeleton s-line w80"></span>
          <span class="skeleton s-line w40"></span>
        </span>
      </div>`;
    }
    return html;
  }

  function withLoading(root, task) {
    if (!root) return Promise.resolve().then(task);
    const timer = setTimeout(() => {
      if (!root.isConnected) return;
      root.innerHTML = skeletonList(3);
      root.setAttribute("aria-busy", "true");
    }, 220);
    return Promise.resolve().then(task).finally(() => {
      clearTimeout(timer);
      if (root.isConnected) root.removeAttribute("aria-busy");
    });
  }

  function toast(msg, tone) {
    let box = $(".toast-box");
    if (!box) {
      box = document.createElement("div");
      box.className = "toast-box";
      box.setAttribute("role", "status");
      box.setAttribute("aria-live", "polite");
      document.body.appendChild(box);
    }
    const item = document.createElement("div");
    item.className = "toast" + (tone === "error" ? " toast-error" : tone === "success" ? " toast-success" : "");
    item.textContent = msg;
    box.appendChild(item);
    setTimeout(() => { item.classList.add("out"); }, 2400);
    setTimeout(() => { item.remove(); }, 2800);
  }

  /* 操作按钮的忙碌态：防重复点击，并在 request/refresh 期间给出反馈 */
  async function withBusy(button, task) {
    if (button) {
      button.classList.add("is-busy");
      button.disabled = true;
    }
    try {
      await task();
    } finally {
      if (button && button.isConnected) {
        button.classList.remove("is-busy");
        button.disabled = false;
      }
    }
  }

  async function borrow(bookId) {
    if (SERVER.online) {
      const avail = availableCount(bookId);
      try {
        const reserved = state.holds.some(h => h.book === Number(bookId) && h.copy && h.reader === currentReader().id);
        if (avail > 0 || reserved) { await LibraryApi.borrow(bookId); toast("借阅成功", "success"); }
        else { await LibraryApi.reserve(bookId); toast("已登记预约，到书后请留意通知"); }
        await refreshServer();
      } catch (e) {
        toast(e.message || "操作失败，请重试", "error");
      }
      return;
    }
    const reader = currentReader();
    const book = bookById(bookId);
    if (!book) return;
    if (activeLoans(reader.id).length >= RULES.maxBooks) {
      return toast(`已达可借上限 ${RULES.maxBooks} 册，请先归还`, "error");
    }
    if (activeLoans(reader.id).some((l) => l.book === Number(bookId))) {
      return toast("这本书你已经在借了", "error");
    }
    const copy = book.copies.find((c) => copyStatus(c) === "available");
    if (!copy) {
      if (hasHold(reader.id, bookId)) return toast("已经预约过这本书了", "error");
      state.holds.push({ id: ++state.seq, reader: reader.id, book: Number(bookId), copy: null, expires: null, created: today() });
      save(state);
      toast("已登记预约，到书后请留意通知");
      return refresh();
    }
    state.loans.push({
      id: ++state.seq, reader: reader.id, copy: copy.id, book: Number(bookId),
      borrowed: today(), due: addDays(today(), RULES.days), returned: null, renewals: 0
    });
    save(state);
    toast(`借阅成功，应还日期 ${addDays(today(), RULES.days)}`, "success");
    refresh();
  }

  async function returnLoan(loanId) {
    if (SERVER.online) {
      try { await LibraryApi.returnLoan(loanId); toast("已归还", "success"); await refreshServer(); }
      catch (e) { toast(e.message || "操作失败，请重试", "error"); }
      return;
    }
    const loan = state.loans.find((l) => l.id === Number(loanId));
    if (!loan) return;
    loan.returned = today();

    const hold = state.holds.find((h) => h.book === loan.book && !h.copy);
    if (hold) {
      hold.copy = loan.copy;
      hold.expires = addDays(today(), Math.round(RULES.holdHours / 24));
      toast("已归还，该书将优先保留给预约读者", "success");
    } else {
      toast("已归还", "success");
    }
    save(state);
    refresh();
  }

  async function renewLoan(loanId) {
    if (SERVER.online) {
      try { await LibraryApi.renew(loanId); toast("已续借，应还日期已顺延", "success"); await refreshServer(); }
      catch (e) { toast(e.message || "操作失败，请重试", "error"); }
      return;
    }
    const loan = state.loans.find((l) => l.id === Number(loanId));
    if (!loan) return;
    if (loan.renewals >= RULES.renewCount) return toast("该书已续借满次数", "error");
    if (overdue(loan)) return toast("逾期图书不能续借", "error");
    if (state.holds.some((h) => h.book === loan.book)) return toast("该书已被他人预约，不能续借", "error");
    loan.renewals += 1;
    loan.due = addDays(loan.due, RULES.renewDays);
    save(state);
    toast(`已续借，应还日期顺延至 ${loan.due}`, "success");
    refresh();
  }

  async function cancelHold(holdId) {
    if (SERVER.online) {
      try { await LibraryApi.cancel(holdId); toast("已取消预约", "success"); await refreshServer(); }
      catch (e) { toast(e.message || "操作失败，请重试", "error"); }
      return;
    }
    state.holds = state.holds.filter((h) => h.id !== Number(holdId));
    save(state);
    toast("已取消预约", "success");
    refresh();
  }

  /* ---------------- 渲染：首页 ---------------- */

  function coverImage(book) {
    if (!/^(LIB-\d{4}|978-[0-9-]+)$/.test(book.isbn)) return "";
    return `<img class="catalog-cover" loading="lazy" alt="" src="assets/covers/${book.isbn}.jpg">`;
  }

  document.addEventListener("error", event => {
    if (event.target.classList?.contains("catalog-cover")) event.target.remove();
  }, true);

  function syncDynamicRules() {
    const homeRules = $("#home-rules");
    if (homeRules) {
      homeRules.innerHTML =
        `每人可借 ${RULES.maxBooks} 册 · 借期 ${RULES.days} 天<br>` +
        `可续借 ${RULES.renewCount} 次 · 每次 ${RULES.renewDays} 天<br>` +
        `预约到书保留 ${RULES.holdHours} 小时`;
    }
    const loanDays = $("#my-loan-days");
    if (loanDays) loanDays.textContent = `${RULES.days} 天`;
    const renewRule = $("#my-renew-rule");
    if (renewRule) renewRule.textContent = `${RULES.renewCount} 次 / ${RULES.renewDays} 天`;
    const holdHours = $("#my-hold-hours");
    if (holdHours) holdHours.textContent = `${RULES.holdHours} 小时`;
  }

  function buildReaderAlertBanner(includeLink) {
    const reader = currentReader();
    const loans = activeLoans(reader.id);
    const holds = holdsOf(reader.id);
    const overdue = loans.filter((l) => daysLeft(l.due) < 0).length;
    const soon = loans.filter((l) => { const d = daysLeft(l.due); return d >= 0 && d <= 3; }).length;
    const arrived = holds.filter((h) => !!h.copy).length;
    if (!overdue && !soon && !arrived) return "";
    const parts = [];
    if (overdue) parts.push(`<b>${overdue}</b> 本已逾期`);
    if (soon) parts.push(`<b>${soon}</b> 本即将到期`);
    if (arrived) parts.push(`<b>${arrived}</b> 本预约已到书`);
    const cls = overdue ? "reader-alert danger" : "reader-alert";
    const link = includeLink ? `<a class="alert-link" href="my.html">前往「我的借阅」 →</a>` : "";
    return `<div class="${cls}"><span>提醒：当前有 ${parts.join("、")}，请及时处理。</span>${link}</div>`;
  }

  async function toggleFavorite(bookId) {
    if (!SERVER.online) {
      toast("请先连接服务器以同步收藏书单", "error");
      openLogin();
      return;
    }
    try {
      const r = await LibraryApi.favorite(bookId);
      SERVER.favorites = new Set((r.favorites || []).map(Number));
      toast(r.favorite ? "已加入书单（已同步至数据库）" : "已移出书单", "success");
      refresh();
    } catch (err) {
      toast(err.message || "操作失败，请重试", "error");
    }
  }

  function renderHome() {
    syncDynamicRules();
    const homeAlert = $("#home-alert");
    if (homeAlert) {
      const html = SERVER.online ? buildReaderAlertBanner(true) : "";
      homeAlert.innerHTML = html;
      homeAlert.hidden = !html;
    }
    const list = $("#home-books");
    if (!list) return;
    const picks = SERVER.online ? SERVER.view.recommendations || [] : BOOKS.slice(0,6).map(b => b.id);
    if (SERVER.online) {
      $(".rec-intro .section-title").textContent = SERVER.view.recommendationTitle || "本馆推荐";
      $(".rec-intro .section-sub").textContent = picks.length ? "优先展示你还没借过的在架图书。" : "暂无新的可借推荐，请前往馆藏检索。";
    }
    list.innerHTML = picks.map((id) => {
      const b = bookById(id);
      return `<a class="rec-cover" href="book.html?id=${b.id}" title="${esc(b.title)} · ${esc(b.author)}" aria-label="${esc(b.title)}">
        <div class="book-cover ${b.cover}"><span>${esc(b.title.slice(0, 8))}</span>${coverImage(b)}</div>
      </a>`;
    }).join("");

    const ranking = $("#reader-ranking");
    if (ranking && SERVER.online && !SERVER.user.admin) {
      $("#reader-hot").hidden = false;
      const hot = SERVER.view.hotBooks || [];
      ranking.innerHTML = hot.map((entry, i) => {
        const [id, score, loans, favs, searches] = entry;
        const b = bookById(id);
        if (!b) return "";
        const stock = availableCount(id);
        const detail = loans !== undefined
          ? `热度 ${score}（借 ${loans} · 藏 ${favs || 0} · 搜 ${searches || 0}）`
          : `${score} 次`;
        return `<a href="book.html?id=${id}"><b>${i+1}</b>
          <div class="book-cover ${b.cover}"><span>${esc(b.title)}</span>${coverImage(b)}</div>
          <strong>${esc(b.title)}</strong>
          <progress aria-label="综合热度" max="${hot[0][1] || 1}" value="${score}"></progress>
          <small>${detail} · ${stock ? "可借 "+ stock +" 册" : "查看预约"}</small></a>`;
      }).join("") || "暂无热度记录";
    }
    const stats = $("#home-stats");
    if (stats) {
      stats.innerHTML = STATS.map((s) => `
        <div class="stat">
          <p class="num">${s.num}<small>/${s.unit}</small></p>
          <p class="label">${s.label}</p>
        </div>`).join("");
    }

    const news = $("#home-news");
    if (news) {
      news.innerHTML = ANNOUNCEMENTS.map((n) => `
        <li><a href="#"><time>${n.date}</time><span>${esc(n.title)}</span></a></li>`).join("");
    }
  }

  /* ---------------- 渲染：检索 ---------------- */

  function renderSearch() {
    const box = $("#search-results");
    if (!box) return;

    const params = new URLSearchParams(location.search);
    const q = (params.get("q") || "").trim();
    const field = params.get("field") || "any";
    const legacy = {TP3:"计算机", I:"文学", K:"历史", C:"社会科学", F:"经济"};
    const cls = params.get("category") || legacy[params.get("cls")] || "";
    const onlyAvail = params.get("avail") === "1";
    const sort = params.get("sort") || "match";

    // 内页检索条回填当前条件
    const mini = $(".mini-search");
    if (mini) {
      const input = mini.querySelector("input[name=q]");
      const select = mini.querySelector("select[name=field]");
      if (input) input.value = q;
      if (select) select.value = field;
      mini.querySelectorAll("input[type=hidden]").forEach(input => input.remove());
      for (const [key, value] of Object.entries({category:cls, avail:onlyAvail ? "1" : "", sort})) {
        if (!value) continue;
        const input = document.createElement("input");
        input.type = "hidden";
        input.name = key;
        input.value = value;
        mini.append(input);
      }
    }

    const fieldOf = (b) => ({
      title: b.title, author: b.author, isbn: b.isbn,
      publisher: b.publisher, any: `${b.title} ${b.author} ${b.isbn} ${b.publisher} ${b.cls}`
    }[field] || b.title);

    let rows = BOOKS.filter((b) => {
      if (q && !String(fieldOf(b)).toLowerCase().includes(q.toLowerCase())) return false;
      if (cls && categoryOf(b) !== cls) return false;
      if (onlyAvail && (b.active === false || availableCount(b.id) === 0)) return false;
      return true;
    });

    if (sort === "year") rows.sort((a, b) => b.year - a.year);
    if (sort === "title") rows.sort((a, b) => a.title.localeCompare(b.title, "zh"));
    if (sort === "avail") rows.sort((a, b) => availableCount(b.id) - availableCount(a.id));

    const total = rows.length;
    const perPage = 8;
    const page = Math.max(1, Number(params.get("page") || 1));
    const pages = Math.max(1, Math.ceil(total / perPage));
    const slice = rows.slice((page - 1) * perPage, page * perPage);

    $("#search-summary").innerHTML = q
      ? `检索「<b>${esc(q)}</b>」，共 <b>${total}</b> 条结果`
      : `馆藏共 <b>${total}</b> 条书目`;

    if (SERVER.online && q && SERVER.trackedSearch !== q.toLowerCase()) {
      SERVER.trackedSearch = q.toLowerCase();
      LibraryApi.track({ keyword: q, resultCount: total, matchedIds: rows.slice(0, 5).map((r) => r.id) }).catch(() => {});
    }

    const qs = (over) => {
      const p = new URLSearchParams({ q, field, category:cls, avail: onlyAvail ? "1" : "", sort, page: String(page) });
      Object.entries(over).forEach(([k, v]) => (v ? p.set(k, v) : p.delete(k)));
      return "search.html?" + p.toString();
    };

    const reader = currentReader();
    box.innerHTML = slice.map((b) => {
      const avail = availableCount(b.id);
      const mine = activeLoans(reader.id).some((l) => l.book === b.id);
      const held = hasHold(reader.id, b.id);
      const tags = [
        `<span class="tag tag-gold">${esc(categoryOf(b))}</span>`,
        `<span class="tag">索书号 ${esc(b.cls)}</span>`,
        avail > 0
          ? `<span class="tag tag-green">在架 ${avail}/${totalCopies(b.id)}</span>`
          : `<span class="tag tag-gray">全部借出</span>`,
        mine ? `<span class="tag tag-red">已在借</span>` : "",
        held ? `<span class="tag tag-red">已预约</span>` : "",
        b.active === false ? `<span class="tag tag-gray">已注销</span>` : ""
      ].filter(Boolean).join("");
      return `
        <article class="result-item">
          <a class="book-cover ${b.cover}" href="book.html?id=${b.id}" aria-hidden="true" tabindex="-1"><span>${esc(b.title.slice(0, 8))}</span>${coverImage(b)}</a>
          <div class="result-main">
            <h3><a href="book.html?id=${b.id}">${esc(b.title)}</a></h3>
            <p class="result-meta">${esc(b.author)} 著 · ${esc(b.publisher)} · ${b.year}</p>
            <p class="result-meta">ISBN ${esc(b.isbn)}</p>
            <p class="result-summary">${esc(b.summary)}</p>
            <div class="result-tags">${tags}</div>
          </div>
          <div class="result-actions">
            ${mine
              ? ""
              : avail > 0
                ? `<button class="btn btn-small" data-borrow="${b.id}">借阅</button>`
                : held
                  ? `<span class="tag tag-gold">已预约</span>`
                  : `<button class="btn btn-small btn-ghost" data-hold="${b.id}">预约</button>`}
            <a class="btn-link" href="book.html?id=${b.id}">查看详情</a>
          </div>
        </article>`;
    }).join("") || emptyState(
      q ? `没有找到与「${q}」匹配的书目` : "馆藏中还没有书目",
      q
        ? "试试更短的关键词，或切换到「任何字段」再检索。"
        : "馆员登记书目后，这里会自动展示。",
      q ? `<a class="btn btn-ghost btn-small" href="search.html?q=&field=any">清空检索条件</a>` : ""
    );

    if ($("#search-facets")) renderFacets(cls, onlyAvail, sort, qs);
    if ($("#search-pager")) renderPager(page, pages, qs);
    ensureFacetToggle(cls, sort);
  }

  /* 移动端：把分面收进一个可折叠的「筛选与排序」行，避免首屏被筛选项占满 */
  function ensureFacetToggle(cls, sort) {
    const facets = $("#search-facets");
    if (!facets) return;
    let btn = $(".facets-toggle");
    if (!btn) {
      btn = document.createElement("button");
      btn.type = "button";
      btn.className = "facets-toggle";
      btn.setAttribute("aria-expanded", "false");
      btn.innerHTML = `<span class="ft-label">筛选与排序</span><span class="ft-value"></span><i aria-hidden="true"></i>`;
      facets.parentNode.insertBefore(btn, facets);
      btn.addEventListener("click", () => {
        const open = facets.classList.toggle("open");
        btn.classList.toggle("open", open);
        btn.setAttribute("aria-expanded", String(open));
      });
    }
    const clsName = cls || "全部分类";
    const sortName = { match: "匹配度", year: "出版年", title: "题名", avail: "在架数量" }[sort] || "匹配度";
    const value = btn.querySelector(".ft-value");
    if (value) value.textContent = `${clsName} · ${sortName}`;
  }

  function renderFacets(cls, onlyAvail, sort, qs) {
    const categories = [...new Set(BOOKS.map(categoryOf))].sort((a,b) => a.localeCompare(b,"zh"));
    const groups = [{ key:"", label:"全部分类" }, ...categories.map(name => ({key:name,label:name}))];
    $("#search-facets").innerHTML = `
      <div class="facet">
        <h4>分类</h4>
        <ul>${groups.map((g) => `
          <li><a class="${g.key === cls ? "on" : ""}" href="${qs({ category: g.key, page: 1 })}">${esc(g.label)}</a></li>`).join("")}
        </ul>
      </div>
      <div class="facet">
        <h4>筛选</h4>
        <ul>
          <li><a class="${onlyAvail ? "on" : ""}" href="${qs({ avail: onlyAvail ? "" : "1", page: 1 })}">仅看可借</a></li>
        </ul>
      </div>
      <div class="facet">
        <h4>排序</h4>
        <ul>
          <li><a class="${sort === "match" ? "on" : ""}" href="${qs({ sort: "match", page: 1 })}">匹配度</a></li>
          <li><a class="${sort === "year" ? "on" : ""}" href="${qs({ sort: "year", page: 1 })}">出版年</a></li>
          <li><a class="${sort === "title" ? "on" : ""}" href="${qs({ sort: "title", page: 1 })}">题名</a></li>
          <li><a class="${sort === "avail" ? "on" : ""}" href="${qs({ sort: "avail", page: 1 })}">在架数量</a></li>
        </ul>
      </div>`;
  }

  function renderPager(page, pages, qs) {
    if (pages <= 1) { $("#search-pager").innerHTML = ""; return; }
    const items = [];
    if (page > 1) items.push(`<a href="${qs({ page: page - 1 })}" rel="prev">上一页</a>`);
    for (let i = 1; i <= pages; i++) {
      items.push(`<a class="${i === page ? "on" : ""}" href="${qs({ page: i })}"${i === page ? ' aria-current="page"' : ""}>${i}</a>`);
    }
    if (page < pages) items.push(`<a href="${qs({ page: page + 1 })}" rel="next">下一页</a>`);
    $("#search-pager").innerHTML = items.join("");
  }

  /* ---------------- 渲染：详情 ---------------- */

  function renderBook() {
    const root = $("#book-detail");
    if (!root) return;
    const id = Number(new URLSearchParams(location.search).get("id") || 1);
    const b = bookById(id) || BOOKS[0];
    if (!b) {
      root.innerHTML = emptyState(
        "馆藏中还没有书目",
        "馆员登记书目后，这里会自动展示。",
        `<a class="btn btn-ghost btn-small" href="search.html?q=&field=any">返回检索</a>`
      );
      return;
    }
    const avail = availableCount(b.id);
    const reader = currentReader();
    const hold = holdsOf(reader.id).find((h) => h.book === b.id) || null;
    const held = !!hold;
    const mine = activeLoans(reader.id).some((l) => l.book === b.id);

    document.title = `${b.title} · 中大图书馆`;
    if (SERVER.online && b.id && SERVER.trackedBook !== b.id) {
      SERVER.trackedBook = b.id;
      LibraryApi.track({ bookId: b.id }).catch(() => {});
    }
    const crumb = $("#book-crumb-title");
    if (crumb) crumb.textContent = b.title;

    const holdNotice = !held ? "" : hold && hold.copy
      ? `<p class="detail-notice">预约已到书，保留至 ${esc(hold.expires || "—")}。请尽快到馆借出，逾期将释放给下一位读者。</p>`
      : `<p class="detail-notice">已登记预约，当前排队中。到书后保留 ${Math.round(RULES.holdHours / 24)} 天，请留意通知。</p>`;

    root.innerHTML = `
      <div class="detail-top">
        <div class="detail-cover book-cover ${b.cover}"><span>${esc(b.title)}</span>${coverImage(b)}</div>
        <div class="detail-info">
          <h2>${esc(b.title)}</h2>
          <p class="detail-author">${esc(b.author)} 著</p>
          <dl class="detail-meta">
            <div><dt>分类</dt><dd>${esc(categoryOf(b))}</dd></div>
            <div><dt>出版社</dt><dd>${esc(b.publisher)}</dd></div>
            <div><dt>出版年</dt><dd>${b.year || "—"}</dd></div>
            <div><dt>ISBN</dt><dd>${esc(b.isbn)}</dd></div>
            <div><dt>索书号</dt><dd>${esc(b.cls)}</dd></div>
            <div><dt>馆藏地</dt><dd>${esc(b.copies[0] ? b.copies[0].location : "—")}</dd></div>
            <div><dt>状态</dt><dd>${avail > 0
              ? `<span class="tag tag-green">可借 ${avail} 册</span>`
              : `<span class="tag tag-gray">全部借出</span>`}</dd></div>
          </dl>
          ${b.active === false ? `<p class="detail-rule red">该书目已注销，停止外借。</p>` : ""}
          <p class="detail-summary">${esc(b.summary)}</p>
          ${holdNotice}
          <div class="detail-actions">
            ${mine ? `<span class="tag tag-gray">你正在借阅这本书</span>` : ""}
            ${!mine && avail > 0 ? `<button class="btn" data-borrow="${b.id}">立即借阅</button>` : ""}
            ${!mine && avail === 0 && !held ? `<button class="btn" data-hold="${b.id}">预约这本书</button>` : ""}
            ${!mine && held ? `<button class="btn btn-ghost" data-cancel-hold="${hold.id}">取消预约</button>` : ""}
            <button class="btn btn-ghost" data-favorite="${b.id}">${SERVER.favorites.has(b.id) ? "★ 已收藏" : "☆ 加入书单"}</button>
            <a class="btn btn-ghost" href="search.html?q=&field=title">返回检索</a>
          </div>
          <p class="detail-rule">借阅规则：每人可借 ${RULES.maxBooks} 册，借期 ${RULES.days} 天，可续借 ${RULES.renewCount} 次，每次 ${RULES.renewDays} 天。</p>
        </div>
      </div>
      <div class="detail-copies">
        <h3 class="section-title">馆藏册信息</h3>
        <p class="section-sub">共 ${totalCopies(b.id)} 册，可借 ${avail} 册。</p>
        <div class="copies-panel">
          <table class="table">
            <thead><tr><th>条码号</th><th>馆藏地</th><th>状态</th><th>操作</th></tr></thead>
            <tbody>
              ${b.copies.map((c) => {
                const st = copyStatus(c);
                const label = st === "available" ? "在架" : st === "held" ? "预约保留" : "已借出";
                const tone = st === "available" ? "tag-green" : st === "held" ? "tag-gold" : "tag-gray";
                return `<tr>
                  <td>${esc(c.barcode)}</td>
                  <td>${esc(c.location)}</td>
                  <td><span class="tag ${tone}">${label}</span></td>
                  <td>${st === "available" && !mine ? `<button class="btn-link" data-borrow="${b.id}">借这本</button>` : "—"}</td>
                </tr>`;
              }).join("") || `<tr><td colspan="4">${emptyState("暂无馆藏册", "馆员可为此书目新增馆藏册。")}</td></tr>`}
            </tbody>
          </table>
        </div>
      </div>`;
  }

  /* ---------------- 渲染：我的借阅 ---------------- */

  function renderMy() {
    const root = $("#my-panel");
    if (!root) return;
    syncDynamicRules();
    const reader = currentReader();
    const loans = activeLoans(reader.id);
    const hist = historyLoans(reader.id);
    const holds = holdsOf(reader.id);

    $("#my-name").textContent = reader.display;
    $("#my-card").textContent = reader.card;
    $("#my-dept").textContent = SERVER.online && SERVER.meType ? SERVER.meType : reader.dept;
    const quota = $("#my-quota");
    quota.textContent = `${loans.length} / ${RULES.maxBooks}`;
    quota.classList.toggle("red", loans.length >= RULES.maxBooks);

    const loanRows = loans.map((l) => {
      const b = bookById(l.book);
      if (!b) return "";
      const left = daysLeft(l.due);
      const over = left < 0;
      const soon = !over && left <= 3;
      const fineText = l.fine > 0
        ? ` · 滞纳金 ¥${Number(l.fine).toFixed(2)}${l.finePaid ? "（已结清）" : ""}`
        : "";
      const dueNote = !l.due ? "" : over ? `逾期 ${-left} 天${fineText}` : left === 0 ? "今天到期" : left <= 3 ? `剩 ${left} 天` : "";
      return `<tr class="${over ? "row-overdue" : soon ? "row-soon" : ""}">
        <td><a class="t-title" href="book.html?id=${b.id}">${esc(b.title)}</a><span class="t-sub">${esc(b.author)}</span></td>
        <td>${l.borrowed || "—"}</td>
        <td><span class="${over ? "due-overdue" : soon ? "due-soon" : ""}">${l.due || "—"}${
          dueNote ? `<span class="due-note">${dueNote}</span>` : ""}</span></td>
        <td>${l.renewals} / ${RULES.renewCount}</td>
        <td class="t-actions">
          <button class="btn-link" data-renew="${l.id}" ${l.renewals >= RULES.renewCount || over ? "disabled" : ""}>续借</button>
          <button class="btn-link" data-return="${l.id}">归还</button>
        </td>
      </tr>`;
    }).join("");

    const holdRows = holds.map((h) => {
      const b = bookById(h.book);
      if (!b) return "";
      const copy = h.copy ? (b.copies.find((c) => c.id === h.copy) || {}) : null;
      const arrived = !!(copy && copy.barcode);
      return `<tr>
        <td><a class="t-title" href="book.html?id=${b.id}">${esc(b.title)}</a><span class="t-sub">${esc(b.author)}</span></td>
        <td>${h.created || "—"}</td>
        <td>${arrived
          ? `<span class="tag tag-gold">已到书</span><span class="t-sub">保留至 ${esc(h.expires || "—")}</span>`
          : `<span class="tag tag-gray">排队中</span>`}</td>
        <td class="t-actions">
          ${arrived && SERVER.online ? `<button class="btn-link" data-borrow="${b.id}">领取</button>` : ""}
          <button class="btn-link" data-cancel-hold="${h.id}">取消预约</button></td>
      </tr>`;
    }).join("");

    const histRows = hist.map((l) => {
      const b = bookById(l.book);
      if (!b) return "";
      return `<tr>
        <td><a class="t-title" href="book.html?id=${b.id}">${esc(b.title)}</a></td>
        <td>${l.borrowed || "—"}</td>
        <td>${l.returned || "—"}</td>
        <td>${l.renewals}</td>
      </tr>`;
    }).join("");

    const favBooks = Array.from(SERVER.favorites).map((id) => bookById(id)).filter(Boolean);
    const favPanel = SERVER.online ? `
      <section class="panel">
        <div class="panel-head"><h2>我的书单 · 已收藏</h2><span class="muted">共 ${favBooks.length} 本 · 多端同步</span></div>
        ${favBooks.length
          ? `<div class="fav-grid">${favBooks.map((b) => `
              <div class="fav-item">
                <a class="t-title" href="book.html?id=${b.id}">${esc(b.title)}</a>
                <span class="t-sub">${esc(b.author)} · 可借 ${availableCount(b.id)} 册</span>
                <button class="btn-link" data-favorite="${b.id}">移出书单</button>
              </div>`).join("")}</div>`
          : emptyState("书单还是空的", "在书目详情页点击「☆ 加入书单」，即可与 Qt 和手机端同步。")}
      </section>` : "";

    root.innerHTML = `
      ${buildReaderAlertBanner(false)}
      <section class="panel">
        <div class="panel-head"><h2>当前借阅</h2><span class="muted">共 ${loans.length} 册 · 上限 ${RULES.maxBooks} 册</span></div>
        ${loans.length
          ? `<div class="panel-body-scroll"><table class="table"><thead><tr><th>书名</th><th>借出日期</th><th>应还日期</th><th>已续借</th><th>操作</th></tr></thead><tbody>${loanRows}</tbody></table></div>`
          : emptyState("当前没有在借图书", "去馆藏检索挑几本，借阅后会显示在这里。",
              `<a class="btn btn-ghost btn-small" href="search.html?q=&field=any">馆藏检索</a>`)}
      </section>
      ${favPanel}
      <section class="panel">
        <div class="panel-head"><h2>我的预约</h2><span class="muted">共 ${holds.length} 条</span></div>
        ${holds.length
          ? `<div class="panel-body-scroll"><table class="table"><thead><tr><th>书名</th><th>预约日期</th><th>状态</th><th>操作</th></tr></thead><tbody>${holdRows}</tbody></table></div>`
          : emptyState("暂无预约记录", "图书全部借出时，可在书目详情页登记预约。")}
      </section>
      <section class="panel">
        <div class="panel-head"><h2>借阅历史</h2><span class="muted">共 ${hist.length} 条</span></div>
        ${hist.length
          ? `<div class="panel-body-scroll"><table class="table"><thead><tr><th>书名</th><th>借出日期</th><th>归还日期</th><th>续借次数</th></tr></thead><tbody>${histRows}</tbody></table></div>`
          : emptyState("还没有归还记录", "归还后的图书会按借阅时间记录在这里。")}
      </section>`;
  }

  /* ---------------- 渲染：管理后台 ---------------- */

  /* ---------------- 管理端 ---------------- */

  const ADMIN_LOGO = `<img src="assets/campus/crest_green.png" alt="中山大学" style="width:100%;height:100%;object-fit:contain;display:block">`;

  /* 侧栏线性图标：统一 1.6 描边、currentColor，随选中态变色 */
  const SIDE_ICONS = {
    grid: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6"><rect x="3" y="3" width="6" height="6" rx="1.8"/><rect x="11" y="3" width="6" height="6" rx="1.8"/><rect x="3" y="11" width="6" height="6" rx="1.8"/><rect x="11" y="11" width="6" height="6" rx="1.8"/></svg>`,
    book: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"><path d="M10 5.6C8 4.2 5.6 4 3.8 4.7v10.2c1.8-.7 4.2-.5 6.2.9 2-1.4 4.4-1.6 6.2-.9V4.7C14.4 4 12 4.2 10 5.6z"/><path d="M10 5.6v10.2"/></svg>`,
    swap: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M4 7.5h10.5l-2.6-2.6M16 12.5H5.5l2.6 2.6"/></svg>`,
    user: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round"><circle cx="10" cy="7.3" r="2.9"/><path d="M4.5 15.7c.8-2.7 3-4 5.5-4s4.7 1.3 5.5 4"/></svg>`,
    back: `<svg viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M8.2 4.6 3.6 9.2l4.6 4.6M4 9.2h12"/></svg>`
  };

  function adminLoginView() {
    return `
      <div class="login-wrap">
        <div class="login-split">
          <div class="login-poster">
            <div class="login-poster-tag">SUN YAT-SEN UNIVERSITY · ADMIN</div>
            <div>
              <div class="login-poster-rule"></div>
              <h2>馆员工作台</h2>
              <p>博学 · 审问 · 慎思 · 明辨 · 笃行</p>
            </div>
          </div>
          <div class="login-card">
            <img class="login-wordmark" src="assets/campus/logo_horiz_green.png" alt="中山大学">
            <div class="login-divider"></div>
            <h1>馆员登录</h1>
            <p class="sub">中山大学图书馆 · 馆务管理系统</p>
            <form id="admin-login-form">
              <div class="login-field">
                <label for="admin-user">馆员账号</label>
                <input id="admin-user" value="admin" autocomplete="username">
              </div>
              <div class="login-field">
                <label for="admin-pass">密码</label>
                <input id="admin-pass" type="password" placeholder="服务端初始化时打印的密码" autocomplete="current-password">
              </div>
              <button class="login-submit" id="admin-login-btn" type="submit">登录</button>
            </form>
            <p class="login-hint">仅限馆员账号。接口 <code>127.0.0.1:8766</code>，密码由服务端 <code>--init</code> 时生成。</p>
          </div>
        </div>
      </div>`;
  }

  function adminShellView() {
    const items = [
      { href: "#top", label: "概览", icon: SIDE_ICONS.grid, on: true },
      { href: "#books", label: "图书管理", icon: SIDE_ICONS.book },
      { href: "#loans", label: "借还管理", icon: SIDE_ICONS.swap },
      { href: "#readers", label: "读者管理", icon: SIDE_ICONS.user }
    ];
    return `
      <div class="shell">
        <aside class="sidebar">
          <div class="side-brand">
            <span class="mark">${ADMIN_LOGO}</span>
            <span><span class="name">中大图书馆</span><span class="en">SYSU LIBRARY</span></span>
          </div>
          <nav class="side-nav">
            ${items.map((i) => `<a class="${i.on ? "on" : ""}" href="${i.href}"><span class="ico">${i.icon}</span>${i.label}</a>`).join("")}
            <a href="index.html"><span class="ico">${SIDE_ICONS.back}</span>返回前台</a>
          </nav>
          <div class="side-archway">
            <img src="assets/campus/archway_watermark.png" alt="康乐园北门">
            <span>康乐园 · 馆务端</span>
          </div>
          <div class="side-foot">馆员工作台 v2.0 · 课程实训</div>
        </aside>
        <main class="main">
          <div class="topbar" id="top">
            <h1>馆员工作台</h1>
            <div class="who">
              <span class="pill">馆员</span>
              <span>${esc(SERVER.user.name)}</span>
              <span class="avatar">${esc((SERVER.user.name || "管").slice(0, 1).toUpperCase())}</span>
              <button class="link-btn" id="admin-logout" style="margin-left:8px">退出</button>
            </div>
          </div>
          <section class="admin-hero">
            <div>
              <div class="admin-hero-eyebrow">中山大学 · 馆员工作台</div>
              <h2>馆务运行概览</h2>
              <p>博学 · 审问 · 慎思 · 明辨 · 笃行</p>
            </div>
            <div class="admin-hero-actions">
              <a class="primary" href="#loans">借还管理</a>
              <a class="ghost" href="#books">图书管理</a>
            </div>
          </section>
          <div class="kpis" id="admin-kpis"></div>
          <div id="analytics"></div>
          <section class="panel" id="books">
            <header><h2>图书管理</h2><span class="hint">书目与馆藏册 · 可办理借出或注销</span></header>
            <table class="table">
              <thead><tr><th>ID</th><th>书名 / ISBN</th><th>作者</th><th>分类</th><th>出版社</th><th>年份</th><th>在架 / 总册</th><th>操作</th></tr></thead>
              <tbody id="admin-books"></tbody>
            </table>
          </section>
          <section class="panel" id="loans">
            <header><h2>借还管理</h2><span class="hint">在借 <b id="admin-loan-count">0</b> 册</span></header>
            <table class="table">
              <thead><tr><th>读者</th><th>书名</th><th>册条码</th><th>借出日期</th><th>应还日期</th><th>状态</th><th>操作</th></tr></thead>
              <tbody id="admin-loans"></tbody>
            </table>
          </section>
          <section class="panel" id="readers">
            <header><h2>读者管理</h2><span class="hint">读者账户、类别与借阅额度</span></header>
            <table class="table">
              <thead><tr><th>姓名</th><th>登录名</th><th>读者证号</th><th>院系</th><th>读者类别</th><th>已借 / 上限</th><th>操作</th></tr></thead>
              <tbody id="admin-readers"></tbody>
            </table>
          </section>
        </main>
      </div>`;
  }

  function renderAdmin() {
    const root = $("#admin-root");
    if (!root) return;

    if (!SERVER.online || !SERVER.user || !SERVER.user.admin) {
      root.innerHTML = adminLoginView();
      const form = $("#admin-login-form");
      if (form) {
        form.addEventListener("submit", async (e) => {
          e.preventDefault();
          const btn = $("#admin-login-btn");
          btn.disabled = true;
          btn.textContent = "登录中…";
          try {
            const u = await LibraryApi.login($("#admin-user").value.trim(), $("#admin-pass").value);
            if (!u.admin) {
              LibraryApi.logout();
              throw new Error("该账号不是馆员账号");
            }
            SERVER.online = true;
            SERVER.user = u;
            await refreshServer();
          } catch (err) {
            btn.disabled = false;
            btn.textContent = "登录";
            toast(err.message || "登录失败，请检查服务端是否启动", "error");
          }
        });
      }
      return;
    }

    root.innerHTML = adminShellView();
    const out = $("#admin-logout");
    if (out) out.addEventListener("click", () => {
      LibraryApi.logout();
      SERVER.online = false;
      SERVER.user = null;
      renderAdmin();
    });
    renderAdminData();
  }

  function chart(title, rows, share = false) {
    const total = rows.reduce((n, row) => n + row[1], 0);
    const scale = share ? total : Math.max(1, ...rows.map(row => row[1]));
    const bars = rows.map(([label, count]) => {
      const percent = (100 * count / scale).toFixed(1);
      return `<div class="loan-bar">
        <span title="${esc(label)}">${esc(label)}</span>
        <progress max="${scale}" value="${count}"></progress>
        <span>${count} 次${share ? " · " + percent + "%" : ""}</span>
      </div>`;
    }).join("");
    return `<section class="panel"><header><h2>${title}</h2></header>
      <div class="loan-bars">${bars || "暂无借阅记录"}</div></section>`;
  }

  function renderAdminData() {
    const view = SERVER.view;
    const top = (view.stats || []).filter(row => row[2] > 0).slice(0, 5).map(row => [row[0], row[2]]);
    $("#analytics").innerHTML = chart("近六个月借阅趋势", view.monthly || [])
      + chart("累计借阅分类占比", view.categoryLoans || [], true)
      + chart("累计借阅前五名", top);
    const totalBooks = BOOKS.length;
    const totalCopiesAll = BOOKS.reduce((s, b) => s + b.copies.length, 0);
    const onLoan = state.loans.filter((l) => !l.returned).length;
    const overdueCount = state.loans.filter((l) => overdue(l)).length;

    const kpis = [
      { num: totalBooks, unit: "种", label: "书目总数" },
      { num: totalCopiesAll, unit: "册", label: "馆藏册数", tone: "accent" },
      { num: onLoan, unit: "册", label: "在借册数" },
      { num: overdueCount, unit: "册", label: "逾期未还", tone: overdueCount ? "warn" : "" },
      { num: READERS.filter((r) => r.role === "reader").length, unit: "人", label: "注册读者" }
    ];
    const kpiRoot = $("#admin-kpis");
    if (kpiRoot) {
      kpiRoot.innerHTML = kpis.map((k) => `
        <div class="kpi ${k.tone || ""}">
          <p class="num">${k.num}<small>${k.unit}</small></p>
          <p class="label">${k.label}</p>
        </div>`).join("");
    }

    const loanCount = $("#admin-loan-count");
    if (loanCount) loanCount.textContent = onLoan;

    const bookRoot = $("#admin-books");
    if (bookRoot) {
      bookRoot.innerHTML = BOOKS.map((b) => `
        <tr>
          <td>${b.id}</td>
          <td><a class="t-title" href="book.html?id=${b.id}">${esc(b.title)}</a><span class="t-sub">${esc(b.isbn)}</span></td>
          <td>${esc(b.author)}</td>
          <td>${esc(categoryOf(b))}</td>
          <td>${esc(b.publisher)}</td>
          <td>${b.year || "—"}</td>
          <td>${availableCount(b.id)} / ${b.copies.length}</td>
          <td class="t-actions">
            <button class="link-btn" data-admin-borrow="${b.id}" ${b.active === false ? "disabled" : ""}>借出</button>
            <button class="link-btn danger" data-admin-bookoff="${b.id}" ${b.active === false ? "disabled" : ""}>注销</button>
            <button class="link-btn" data-admin-bookon="${b.id}" ${b.active === false ? "" : "disabled"}>恢复</button>
          </td>
        </tr>`).join("");
    }

    const loanRoot = $("#admin-loans");
    if (loanRoot) {
      const rows = state.loans.filter((l) => !l.returned).map((l) => {
        const b = bookById(l.book) || { title: "—", copies: [] };
        const r = readerById(l.reader);
        const copy = (b.copies || []).find((c) => c.id === l.copy) || {};
        return `<tr>
          <td>${esc(r ? r.display : "—")}</td>
          <td>${esc(b.title)}</td>
          <td>${esc(copy.barcode || "—")}</td>
          <td>${l.borrowed || "—"}</td>
          <td>${l.due || "—"}</td>
          <td>${overdue(l) ? `<span class="pill pill-red">逾期</span>` : `<span class="pill">在借</span>`}</td>
          <td class="t-actions"><button class="link-btn" data-return="${l.id}">办理归还</button></td>
        </tr>`;
      }).join("");
      loanRoot.innerHTML = rows || `<tr><td colspan="7">${emptyState("当前没有在借记录", "读者借出图书后会出现在这里。")}</td></tr>`;
    }

    const readerRoot = $("#admin-readers");
    if (readerRoot) {
      const readers = READERS.filter((r) => r.role === "reader");
      readerRoot.innerHTML = readers.map((r) => {
        const off = r.active === false;
        return `<tr>
          <td>${esc(r.display)}</td>
          <td>${esc(r.name)}</td>
          <td>${esc(r.card)}</td>
          <td>${esc(r.dept)}</td>
          <td>${esc(r.type || "—")}</td>
          <td>${activeLoans(r.id).length} / ${RULES.maxBooks}</td>
          <td class="t-actions">
            <button class="link-btn danger" data-admin-useroff="${r.id}" ${off ? "disabled" : ""}>注销</button>
            <button class="link-btn" data-admin-useron="${r.id}" ${off ? "" : "disabled"}>恢复</button>
          </td>
        </tr>`;
      }).join("") || `<tr><td colspan="7">${emptyState("暂无读者账户", "新建读者后可在此管理借阅额度与账户状态。")}</td></tr>`;
    }
  }

  /* ---------------- 移动端导航 ---------------- */

  function buildMobileNav() {
    const navbar = $(".navbar");
    const menu = $(".nav-menu");
    if (!navbar || !menu || $(".nav-toggle")) return;

    const toggle = document.createElement("button");
    toggle.type = "button";
    toggle.className = "nav-toggle";
    toggle.setAttribute("aria-label", "打开导航菜单");
    toggle.setAttribute("aria-expanded", "false");
    toggle.innerHTML = "<i></i><i></i><i></i>";
    navbar.appendChild(toggle);

    const setOpen = (open) => {
      document.body.classList.toggle("nav-open", open);
      toggle.setAttribute("aria-expanded", String(open));
      toggle.setAttribute("aria-label", open ? "关闭导航菜单" : "打开导航菜单");
    };
    toggle.addEventListener("click", (e) => {
      e.stopPropagation();
      setOpen(!document.body.classList.contains("nav-open"));
    });
    document.addEventListener("click", (e) => {
      if (!document.body.classList.contains("nav-open")) return;
      if (e.target.closest(".nav-menu") || e.target.closest(".nav-toggle")) return;
      setOpen(false);
    });
    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") setOpen(false);
    });
    window.addEventListener("resize", () => {
      if (window.innerWidth > 860) setOpen(false);
    });
  }

  /* ---------------- 事件 ---------------- */

  function lendToReader(bookId) {
    const book = bookById(bookId);
    const readers = READERS.filter(r => r.role === "reader" && r.active);
    if (!SERVER.online || !book || !readers.length) return toast("请连接服务器并添加有效读者", "error");
    const dialog = document.createElement("dialog");
    dialog.className = "lend-dialog";
    dialog.innerHTML = `<form>
      <h2>办理借出</h2>
      <p>${esc(book.title)} · ${esc(book.isbn)}</p>
      <label>读者账号<select required><option value="">请选择读者</option></select></label>
      <div><button type="button">取消</button><button type="submit">确认借出</button></div>
    </form>`;
    const select = dialog.querySelector("select");
    readers.forEach(r => select.add(new Option(r.name, r.id)));
    dialog.querySelector("button").onclick = () => dialog.close();
    dialog.onclose = () => dialog.remove();
    dialog.querySelector("form").onsubmit = event => {
      event.preventDefault();
      withBusy(dialog.querySelector("[type=submit]"), async () => {
        try {
          await LibraryApi.lend(Number(bookId), Number(select.value));
          dialog.close();
          toast("借出成功", "success");
          await refreshServer();
        } catch (err) {
          dialog.close();
          toast(err.message, "error");
        }
      });
    };
    document.body.append(dialog);
    dialog.showModal();
  }

  async function adminToggle(id, action, label) {
    if (!SERVER.online) return toast("请先连接服务器再执行管理操作", "error");
    try {
      await LibraryApi[action](id);
      toast(label + "成功", "success");
      await refreshServer();
    } catch (err) {
      toast(err.message || "操作失败，请重试", "error");
    }
  }

  document.addEventListener("click", (e) => {
    const t = e.target.closest("[data-borrow],[data-hold],[data-return],[data-renew],[data-cancel-hold],[data-favorite],[data-admin-borrow],[data-admin-bookoff],[data-admin-bookon],[data-admin-useroff],[data-admin-useron]");
    if (!t) return;
    e.preventDefault();
    if (t.dataset.borrow) withBusy(t, () => borrow(t.dataset.borrow));
    else if (t.dataset.adminBorrow) lendToReader(t.dataset.adminBorrow);
    else if (t.dataset.hold) withBusy(t, () => borrow(t.dataset.hold));
    else if (t.dataset.return) withBusy(t, () => returnLoan(t.dataset.return));
    else if (t.dataset.renew) withBusy(t, () => renewLoan(t.dataset.renew));
    else if (t.dataset.cancelHold) withBusy(t, () => cancelHold(t.dataset.cancelHold));
    else if (t.dataset.favorite) withBusy(t, () => toggleFavorite(t.dataset.favorite));
    else if (t.dataset.adminBookoff) withBusy(t, () => adminToggle(t.dataset.adminBookoff, "bookOff", "注销"));
    else if (t.dataset.adminBookon) withBusy(t, () => adminToggle(t.dataset.adminBookon, "bookOn", "恢复"));
    else if (t.dataset.adminUseroff) withBusy(t, () => adminToggle(t.dataset.adminUseroff, "userOff", "注销"));
    else if (t.dataset.adminUseron) withBusy(t, () => adminToggle(t.dataset.adminUseron, "userOn", "恢复"));
  });

  function refresh() {
    const page = document.body.dataset.page;
    if (page === "home") renderHome();
    if (page === "search") renderSearch();
    if (page === "book") renderBook();
    if (page === "my") renderMy();
    if (page === "admin") renderAdmin();
  }

  /* ---------------- 登录与服务端会话 ---------------- */

  function renderSession() {
    const box = $(".nav-user");
    if (!box) return;
    let demoBar = $("#offline-demo-bar");
    if (SERVER.online && SERVER.user) {
      if (demoBar) demoBar.remove();
      const initial = String(SERVER.user.name || "?").slice(0, 1).toUpperCase();
      box.innerHTML = `
        <span class="conn-badge online">已连服务端</span>
        <span class="avatar">${esc(initial)}</span>
        <span class="name">${esc(SERVER.user.name)}${SERVER.user.admin ? " · 馆员" : ""}</span>
        <button class="linkish" id="session-logout">退出</button>`;
      const out = $("#session-logout");
      if (out) out.addEventListener("click", () => {
        LibraryApi.logout();
        SERVER.online = false;
        SERVER.user = null;
        location.reload();
      });
    } else {
      box.innerHTML = `
        <span class="conn-badge offline">本地演示模式</span>
        <span class="avatar">访</span>
        <button class="linkish" id="session-login">连接服务器</button>`;
      const btn = $("#session-login");
      if (btn) btn.addEventListener("click", openLogin);
      if (!demoBar && document.body.dataset.page !== "admin") {
        demoBar = document.createElement("div");
        demoBar.id = "offline-demo-bar";
        demoBar.className = "offline-demo-bar";
        demoBar.innerHTML = `<span>当前为 <b>离线演示模式</b>（本地示例数据），连接服务端后即可实时同步真实馆藏与五端借阅记录。</span><button type="button" id="demo-bar-connect">立即连接服务端</button>`;
        document.body.appendChild(demoBar);
        $("#demo-bar-connect").addEventListener("click", openLogin);
      }
    }
  }

  function openLogin() {
    if ($("#login-modal")) return;
    const mask = document.createElement("div");
    mask.id = "login-modal";
    mask.className = "modal-mask";
    mask.innerHTML = `
      <div class="modal">
        <h3>连接图书馆服务端</h3>
        <p class="muted">接口地址 <code>${esc(LibraryApi.base)}</code>。账号密码由服务端 <code>--init</code> 时打印。</p>
        <label>账号<input id="login-name" value="reader1" autocomplete="username"></label>
        <label>密码<input id="login-pass" type="password" placeholder="初始化时打印的密码" autocomplete="current-password"></label>
        <div class="modal-actions">
          <button class="btn" id="login-submit">登录</button>
          <button class="btn btn-ghost" id="login-cancel">取消</button>
        </div>
      </div>`;
    document.body.appendChild(mask);
    const close = () => mask.remove();
    $("#login-cancel").addEventListener("click", close);
    mask.addEventListener("click", (e) => { if (e.target === mask) close(); });

    const submit = async () => {
      const btn = $("#login-submit");
      btn.disabled = true;
      btn.textContent = "连接中…";
      try {
        const u = await LibraryApi.login($("#login-name").value.trim(), $("#login-pass").value);
        SERVER.online = true;
        SERVER.user = u;
        mask.remove();
        renderSession();
        await refreshServer();
        toast(`已连接服务端，当前账号 ${u.name}`);
      } catch (e) {
        btn.disabled = false;
        btn.textContent = "登录";
        toast(e.message || "连接失败，请检查服务端是否启动", "error");
      }
    };
    $("#login-submit").addEventListener("click", submit);
    $("#login-pass").addEventListener("keydown", (e) => { if (e.key === "Enter") submit(); });
    setTimeout(() => { const n = $("#login-name"); if (n) n.focus(); }, 30);
  }

  document.addEventListener("DOMContentLoaded", async () => {
    const page = document.body.dataset.page;
    buildMobileNav();

    if (page === "home") {
      const form = $("#search-form");
      if (form) {
        form.addEventListener("submit", (e) => {
          e.preventDefault();
          const q = form.querySelector("input[name=q]").value.trim();
          const field = form.querySelector("select[name=field]").value;
          location.href = `search.html?q=${encodeURIComponent(q)}&field=${field}`;
        });
      }
    }

    if (typeof LibraryApi !== "undefined" && LibraryApi.online) {
      SERVER.online = true;
      SERVER.user = LibraryApi.user;
      const roots = { home: "#home-books", search: "#search-results", book: "#book-detail", my: "#my-panel" };
      try {
        await withLoading($(roots[page]), () => refreshServer());
      } catch (e) {
        LibraryApi.logout();
        SERVER.online = false;
        SERVER.user = null;
        toast("连接服务端失败，已切换为演示数据", "error");
      }
    }

    renderSession();
    refresh();

    // Lightweight version-based auto-refresh every 3s when online
    let pollBusy = false;
    setInterval(async () => {
      if (!SERVER.online || document.hidden || pollBusy || $("#login-modal") || document.querySelector("dialog[open]")) return;
      const activeTag = document.activeElement ? document.activeElement.tagName : "";
      if (activeTag === "INPUT" || activeTag === "TEXTAREA" || activeTag === "SELECT") return;
      pollBusy = true;
      try {
        const res = await LibraryApi.version();
        const ver = Number(res.version || 0);
        if (ver > 0 && ver !== SERVER.version) {
          await refreshServer();
        }
      } catch (e) { /* keep silent during background poll */ }
      finally { pollBusy = false; }
    }, 3000);
  });

  window.Lib = { state, SERVER, borrow, returnLoan, renewLoan, cancelHold, toast, refresh };
})();
