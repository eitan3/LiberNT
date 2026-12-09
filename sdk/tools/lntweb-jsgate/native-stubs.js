/*
 * PROJECT:     LiberNT HTML document
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The native stubs of the JS gate: the __lnt host object of bootstrap.js as plain JS; the
 *              natives qrun.c provides are looked up on the global object
 * COPYRIGHT:   Copyright 2026 Eitan Hadar
 */

if (typeof URL === "undefined") globalThis.URL = class URL { constructor(u, b) { this.href = String(u); } toString() { return this.href; } };
if (typeof URLSearchParams === "undefined") globalThis.URLSearchParams = class URLSearchParams { constructor() {} get() { return null; } };
if (typeof Intl === "undefined") globalThis.Intl = { DateTimeFormat: class { format(d) { return String(d); } resolvedOptions() { return { timeZone: "UTC" }; } }, NumberFormat: class { format(n) { return String(n); } }, Collator: class { compare(a, b) { return a < b ? -1 : a > b ? 1 : 0; } } };

var __print = print;
var __timers = [];
var __fails = 0, __oks = 0;
globalThis.__lnt = new Proxy({
  userAgent: "Mozilla/4.0 (compatible; MSIE 7.0)", language: "en-US", screenWidth: 800, screenHeight: 600,
  viewportWidth: 800, viewportHeight: 600, refBase: 0,
  evalScript: (code, name) => (0, eval)(code),
  fetch: name => { const b = String(name).split("/").pop(); __print("fetch " + b); return b in __FILES ? __FILES[b] : null; },
  setTimer: (id, ms) => { __timers.push(id); },
  clearTimer: () => {},
  report: m => __print("REPORT: " + m),
  state: () => {}, scroll: () => [0, 0], discarded: () => false,
  external: (op, h, name, ...a) => { if (op === 7) return __external; if (op === 3) return 3; if (op === 18) __print("FOREIGN " + name + ": " + a[0]); return undefined; },
  frame: (id, url) => 1001,
  hostMethod: f => typeof __hostMethod === "function" ? __hostMethod(f) : undefined, keywordNames: f => typeof __keywordNames === "function" ? __keywordNames(f) : undefined, legacyScript: f => typeof __keywordNames === "function" ? __keywordNames(f) : undefined, deleteHook: (o, f) => typeof __deleteHook === "function" ? __deleteHook(o, f) : undefined, jscriptFunctions: f => typeof __jscriptFunctions === "function" ? __jscriptFunctions(f) : undefined, typeofUnknown: f => typeof __typeofUnknown === "function" ? __typeofUnknown(f) : undefined, measure: () => null, box: () => null, boxes: () => [],
  request: () => null, storage: () => null, cookie: () => "",
}, { get: (t, k) => k in t ? t[k] : (n => typeof globalThis[n] === "function" ? globalThis[n] : () => undefined)({ hostMethod: "__hostMethod", deleteHook: "__deleteHook", keywordNames: "__keywordNames", legacyScript: "__keywordNames", jscriptFunctions: "__jscriptFunctions", typeofUnknown: "__typeofUnknown", windowExpando: "__windowExpando", legacyArguments: "__legacyArguments" }[k]) });
var __external = {
  nullDisp: null, testHostContext: () => function () {},
  ok: (b, m) => { if (b) __oks++; else { __fails++; __print("FAIL: " + m); } },
  broken: e => false, trace: m => __print("trace: " + m), win_skip: m => __print("skip: " + m),
  reportSuccess: () => __print("reportSuccess"), todo_wine_ok: (b, m) => __print("todo " + b + " " + m),
};
