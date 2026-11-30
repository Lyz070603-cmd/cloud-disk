/* =====================================================================
   Cloudisk 前端公共脚本
   通过 /file/upload_files/cloudisk.js 访问（复用 C++ 里已注册的 Static 路由）
   暴露全局对象 window.CD
   ===================================================================== */
window.CD = (function () {
  "use strict";

  var SIGN_IN = "/static/view/signin.html";
  var HOME = "/static/view/home.html";

  /* ---------- 轻提示 ---------- */
  function toast(message, type) {
    var wrap = document.getElementById("toastWrap");
    if (!wrap) {
      wrap = document.createElement("div");
      wrap.id = "toastWrap";
      wrap.className = "toast-wrap";
      document.body.appendChild(wrap);
    }
    var el = document.createElement("div");
    el.className = "toast " + (type || "ok");
    el.textContent = message;
    wrap.appendChild(el);
    setTimeout(function () {
      el.style.transition = "opacity .2s";
      el.style.opacity = "0";
      setTimeout(function () { el.remove(); }, 220);
    }, 3000);
  }

  /* ---------- 登录态 ---------- */
  function auth() {
    return {
      username: localStorage.getItem("username") || "",
      token: localStorage.getItem("token") || ""
    };
  }

  function isLoggedIn() {
    var a = auth();
    return !!(a.username && a.token);
  }

  // 没登录就跳登录页；返回是否已登录
  function requireAuth() {
    if (isLoggedIn()) { return true; }
    window.location.replace(SIGN_IN);
    return false;
  }

  // 拼查询串：username=xxx&token=yyy（已编码）
  function queryParams() {
    var a = auth();
    return "username=" + encodeURIComponent(a.username) +
           "&token=" + encodeURIComponent(a.token);
  }

  function logout() {
    localStorage.removeItem("token");
    localStorage.removeItem("username");
    window.location.replace(SIGN_IN);
  }

  /* ---------- 请求封装 ---------- */
  // 统一返回文本，页面自己判断是 JSON 还是纯文本
  function fetchText(url, options) {
    return fetch(url, options || {}).then(function (resp) {
      return resp.text();
    });
  }

  // 表单编码 POST
  function postForm(url, data) {
    var body = new URLSearchParams();
    Object.keys(data || {}).forEach(function (k) { body.append(k, data[k]); });
    return fetchText(url, {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded;charset=UTF-8" },
      body: body
    });
  }

  function isJsonObject(text) {
    var t = (text || "").trim();
    return t.charAt(0) === "{";
  }

  function isJsonArray(text) {
    var t = (text || "").trim();
    return t.charAt(0) === "[";
  }

  /* ---------- 后端文本 -> 中文提示 ---------- */
  function humanError(text) {
    var t = (text || "").trim();
    var map = {
      "Signin Failed": "用户名或密码错误",
      "Login Failed": "用户名或密码错误",
      "Signup Failed": "注册失败：用户名可能已存在",
      "Upload Failed": "上传失败",
      "Not Login": "登录已过期，请重新登录",
      "error": "服务器处理出错（请检查数据库是否已连接）",
      "download_base_url 未配置": "服务端未配置下载服务器地址"
    };
    if (!t) { return "服务器没有返回内容，请查看服务端日志"; }
    return map[t] || t;
  }

  /* ---------- 登录态失效 ---------- */
  // 后端返回 "Not Login" 说明 token 过期/失效（HTTP 401）
  function isNotLogin(text) {
    return String(text || "").trim() === "Not Login";
  }

  // 清理本地登录态并回到登录页
  function onAuthLost() {
    localStorage.removeItem("token");
    localStorage.removeItem("username");
    window.location.replace(SIGN_IN);
  }

  /* ---------- 展示格式化 ---------- */
  function formatBytes(n) {
    n = Number(n) || 0;
    if (n < 1024) { return n + " B"; }
    var units = ["KB", "MB", "GB", "TB"];
    var v = n / 1024;
    var i = 0;
    while (v >= 1024 && i < units.length - 1) { v /= 1024; i++; }
    return (v >= 10 ? v.toFixed(0) : v.toFixed(1)) + " " + units[i];
  }

  function formatDate(value) {
    var s = String(value || "").trim();
    if (!s) { return "-"; }
    s = s.replace("T", " ").replace(/\.\d+Z?$/, "").replace(/Z$/, "");
    return s;
  }

  function shortHash(hash, keep) {
    var s = String(hash || "");
    keep = keep || 12;
    return s.length > keep ? s.slice(0, keep) + "…" : s;
  }

  /* ---------- 图标（内联 SVG 片段） ---------- */
  var ICONS = {
    cloud: '<svg viewBox="0 0 24 24" fill="none"><path d="M7.5 18.5a4.5 4.5 0 0 1-.6-8.96A6 6 0 0 1 18.4 9.6a4.2 4.2 0 0 1-.9 8.9H7.5Z" fill="currentColor"/></svg>',
    file: '<svg viewBox="0 0 24 24" fill="none"><path d="M6.5 3.5h7l4 4v13H6.5v-17Z" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"/><path d="M13.5 3.5v4h4" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"/></svg>',
    upload: '<svg viewBox="0 0 24 24" fill="none"><path d="M12 15.5V5.8" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><path d="M8.2 9.2 12 5.4l3.8 3.8" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/><path d="M5.5 15.5v2.2a1.3 1.3 0 0 0 1.3 1.3h10.4a1.3 1.3 0 0 0 1.3-1.3v-2.2" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>',
    download: '<svg viewBox="0 0 24 24" fill="none"><path d="M12 4.5v9.7" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><path d="M8.2 10.6 12 14.4l3.8-3.8" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/><path d="M5.5 16v1.7a1.3 1.3 0 0 0 1.3 1.3h10.4a1.3 1.3 0 0 0 1.3-1.3V16" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg>',
    refresh: '<svg viewBox="0 0 24 24" fill="none"><path d="M19 12a7 7 0 1 1-2.05-4.95" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><path d="M19.2 4.6v4.2H15" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg>',
    logout: '<svg viewBox="0 0 24 24" fill="none"><path d="M14.5 5H6.8A1.3 1.3 0 0 0 5.5 6.3v11.4A1.3 1.3 0 0 0 6.8 19h7.7" stroke="currentColor" stroke-width="1.7" stroke-linecap="round"/><path d="M13.5 12h6.5m0 0-2.6-2.6M20 12l-2.6 2.6" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"/></svg>',
    folder: '<svg viewBox="0 0 24 24" fill="none"><path d="M4.5 7.2c0-.9.7-1.6 1.6-1.6h3.4l1.6 1.8h6.8c.9 0 1.6.7 1.6 1.6v7.4c0 .9-.7 1.6-1.6 1.6H6.1c-.9 0-1.6-.7-1.6-1.6V7.2Z" stroke="currentColor" stroke-width="1.6" stroke-linejoin="round"/></svg>'
  };

  return {
    SIGN_IN: SIGN_IN,
    HOME: HOME,
    toast: toast,
    auth: auth,
    isLoggedIn: isLoggedIn,
    requireAuth: requireAuth,
    queryParams: queryParams,
    logout: logout,
    fetchText: fetchText,
    postForm: postForm,
    isJsonObject: isJsonObject,
    isJsonArray: isJsonArray,
    isNotLogin: isNotLogin,
    onAuthLost: onAuthLost,
    humanError: humanError,
    formatBytes: formatBytes,
    formatDate: formatDate,
    shortHash: shortHash,
    icons: ICONS
  };
})();