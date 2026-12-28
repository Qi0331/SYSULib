/* 与 C++ 服务端（LibraryServer 的 HTTP 层，默认 127.0.0.1:8766）通信 */
window.LibraryApi = (function () {
  "use strict";

  const API_HOST = (function () {
    const host = location.hostname;
    const local = !host || host === "localhost" || host === "127.0.0.1";
    return "http://" + (local ? "127.0.0.1" : host) + ":" + (window.libraryHttpPort || 8766) + "/api";
  })();
  const BASE = localStorage.getItem("campus-api-base") || API_HOST;
  let token = localStorage.getItem("campus-token") || "";
  let user = null;
  try { user = JSON.parse(localStorage.getItem("campus-user") || "null"); } catch (e) { user = null; }

  function endpoint(path) {
    return BASE.replace(/\/api$/, "") + path;
  }

  async function post(payload, timeoutMs) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), timeoutMs || 8000);
    try {
      const res = await fetch(BASE, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(Object.assign({ token: token }, payload)),
        signal: controller.signal
      });
      if (!res.ok) throw new Error("服务端返回 " + res.status);
      const data = await res.json();
      if (data.error) throw new Error(data.error);
      return data;
    } catch (e) {
      if (e.name === "AbortError") throw new Error("连接超时，请检查服务端是否在运行");
      if (e instanceof TypeError || /fetch/i.test(e.message || "")) {
        throw new Error("无法连接服务端，请先运行 LibraryCpp\\Start-Web.cmd");
      }
      throw e;
    } finally {
      clearTimeout(timer);
    }
  }

  return {
    get base() { return BASE; },
    get user() { return user; },
    get online() { return !!token; },

    setBase(url) {
      localStorage.setItem("campus-api-base", url);
      location.reload();
    },

    async health() {
      const res = await fetch(endpoint("/api/health"), { cache: "no-store" });
      return res.json();
    },

    async login(name, password) {
      const r = await post({ op: "login", name: name, password: password }, 6000);
      token = r.token;
      user = { name: r.name || name, admin: !!r.admin, id: r.id || 0 };
      localStorage.setItem("campus-token", token);
      localStorage.setItem("campus-user", JSON.stringify(user));
      return user;
    },

    logout() {
      token = "";
      user = null;
      localStorage.removeItem("campus-token");
      localStorage.removeItem("campus-user");
    },

    view() { return post({ op: "view" }); },
    version() { return post({ op: "version" }, 4000); },
    track(payload) { return post(Object.assign({ op: "track" }, payload || {}), 4000); },
    changePassword(oldPassword, newPassword) {
      return post({ op: "changepwd", old_password: oldPassword, new_password: newPassword });
    },
    borrow(id) { return post({ op: "borrow", id: id }); },
    lend(id, readerId) { return post({ op: "borrow", id, readerId }); },
    reserve(id) { return post({ op: "reserve", id: id }); },
    returnLoan(id) { return post({ op: "return", id: id }); },
    payFine(id) { return post({ op: "payfine", id: id }); },
    renew(id) { return post({ op: "renew", id: id }); },
    cancel(id) { return post({ op: "cancel", id: id }); },
    favorite(id, on) {
      const p = { op: "favorite", id: Number(id) };
      if (typeof on === "boolean") p.on = on;
      return post(p);
    },
    bookOff(id) { return post({ op: "bookoff", id: id }); },
    bookOn(id) { return post({ op: "bookon", id: id }); },
    userOff(id) { return post({ op: "useroff", id: id }); },
    userOn(id) { return post({ op: "useron", id: id }); }
  };
})();
