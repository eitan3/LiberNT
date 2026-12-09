/*
 * PROJECT:     LiberNT Web View
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Browser globals on top of linkedom, bridged to the native view through __lnt
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 */

(function () {
    "use strict";
    const N = globalThis.__lnt;
    const g = globalThis;

    const console = {};
    for (const name of ["log", "info", "warn", "error", "debug", "trace", "table", "dir", "group", "groupCollapsed",
                        "groupEnd", "time", "timeEnd", "count", "assert"])
        console[name] = () => {};
    g.console = console;

    const refs = new Map();
    const refIds = new WeakMap();
    let nextRef = 1;
    g.__lntRef = object => {
        if (!refIds.has(object)) { refIds.set(object, nextRef); refs.set(nextRef++, object); }
        return refIds.get(object);
    };
    g.__lntDeref = id => refs.get(id);
    g.__lntCall = (id, args) => {
        const fn = refs.get(id);
        return typeof fn === "function" ? fn.apply(g, args) : undefined;
    };

    const OP = { call: 0, get: 1, put: 2, describe: 3, enumerate: 4, next: 5, release: 6, object: 7 };
    const hostProxies = new Map();
    const hostIds = new WeakMap();
    const deferredValues = new WeakMap();
    const plain = value => deferredValues.has(value) ? deferredValues.get(value)() : value;
    const invoke = (op, handle, name, args) => N.external(op, handle, name, ...args.map(plain));
    const deferred = (handle, name) => {
        let done = false, value;
        const read = () => {
            if (!done) { value = N.external(OP.get, handle, name); done = true; }
            return value;
        };
        const proxy = new Proxy(function () {}, {
            apply: (target, self, args) => invoke(OP.call, handle, name, args),
            get: (target, key) => {
                if (key === Symbol.toPrimitive)
                    return () => { const v = read(); return v !== null && typeof v === "object" ? String(v) : v; };
                if (key === "toJSON" || key === "valueOf")
                    return () => read();
                if (key === "toString")
                    return () => String(read());
                const v = read();
                if (v === null || v === undefined)
                    return undefined;
                const member = Object(v)[key];
                return typeof member === "function" && !hostIds.has(v) ? member.bind(v) : member;
            },
            set: (target, key, item) => { const v = read(); if (v !== null && v !== undefined) v[key] = item; return true; },
            has: (target, key) => { const v = read(); return v !== null && typeof v === "object" && key in v; },
        });
        deferredValues.set(proxy, read);
        return proxy;
    };
    const member = (handle, kinds, name) => {
        let kind = kinds.get(name);
        if (kind === undefined) {
            kind = N.external(OP.describe, handle, name);
            kinds.set(name, kind);
        }
        if (kind === 1)
            return (...args) => invoke(OP.call, handle, name, args);
        if (kind === 2)
            return N.external(OP.get, handle, name);
        if (kind === 3)
            return deferred(handle, name);
        return undefined;
    };
    g.__lntHost = handle => {
        let proxy = hostProxies.get(handle);
        if (!proxy) {
            const kinds = new Map();
            proxy = new Proxy({}, {
                get: (target, name) => typeof name === "string" && name !== "then" ? member(handle, kinds, name) : undefined,
                set: (target, name, value) => { if (typeof name === "string") N.external(OP.put, handle, name, plain(value)); return true; },
                has: (target, name) => {
                    if (typeof name !== "string")
                        return false;
                    if (!kinds.has(name))
                        kinds.set(name, N.external(OP.describe, handle, name));
                    return kinds.get(name) !== 0;
                },
            });
            hostProxies.set(handle, proxy);
            hostIds.set(proxy, handle);
        }
        return proxy;
    };
    g.__lntHostId = value => hostIds.get(plain(value));
    Object.defineProperty(g, "external", { configurable: true, enumerable: true, get: () => N.external(OP.object, 0, ""), set: () => {} });

    g.Enumerator = class Enumerator {
        constructor(collection) {
            const source = plain(collection);
            const handle = hostIds.get(source);
            this.items = [];
            this.index = 0;
            if (handle !== undefined) {
                const iterator = N.external(OP.enumerate, handle, "");
                try {
                    for (;;) {
                        const [end, value] = N.external(OP.next, iterator, "");
                        if (end)
                            break;
                        this.items.push(value);
                    }
                } finally {
                    N.external(OP.release, iterator, "");
                }
            } else if (source !== null && source !== undefined) {
                if (typeof source[Symbol.iterator] === "function")
                    this.items = Array.from(source);
                else if (typeof source.length === "number")
                    for (let i = 0; i < source.length; i++)
                        this.items.push(typeof source.item === "function" ? source.item(i) : source[i]);
            }
        }
        atEnd() { return this.index >= this.items.length; }
        item() { return this.index < this.items.length ? this.items[this.index] : undefined; }
        moveFirst() { this.index = 0; }
        moveNext() { if (this.index < this.items.length) this.index++; }
    };

    const EVENTS = {
        abort: 0, activate: 1, afterprint: 0, afterupdate: 1, beforeactivate: 3, beforecopy: 3, beforecut: 3,
        beforedeactivate: 3, beforeeditfocus: 3, beforepaste: 3, beforeprint: 0, beforeunload: 2, beforeupdate: 3, blur: 0,
        cellchange: 1, change: 1, click: 3, contextmenu: 3, controlselect: 3, copy: 3, cut: 3, dataavailable: 1,
        datasetchanged: 1, datasetcomplete: 1, dblclick: 3, deactivate: 1, drag: 3, dragend: 1, dragenter: 3, dragleave: 1,
        dragover: 3, dragstart: 3, drop: 3, error: 0, errorupdate: 1, filterchange: 0, focus: 0, focusin: 1, focusout: 1,
        hashchange: 0, help: 3, input: 1, keydown: 3, keypress: 3, keyup: 3, layoutcomplete: 0, load: 0, losecapture: 0,
        mousedown: 3, mouseenter: 0, mouseleave: 0, mousemove: 3, mouseout: 3, mouseover: 3, mouseup: 3, mousewheel: 3,
        move: 1, moveend: 1, movestart: 3, page: 0, paste: 3, popstate: 0, propertychange: 0, readystatechange: 0, reset: 3,
        resize: 0, resizeend: 1, resizestart: 3, rowenter: 1, rowexit: 3, rowsdelete: 1, rowsinserted: 1, scroll: 1,
        select: 1, selectionchange: 0, selectstart: 3, stop: 0, submit: 3, unload: 0,
    };
    const WINDOW_EVENTS = ["load", "unload", "beforeunload", "focus", "blur", "resize", "scroll", "help", "hashchange",
                           "popstate", "beforeprint", "afterprint"];
    const BODY_TO_WINDOW = new Set(["afterprint", "beforeprint", "beforeunload", "blur", "focus", "load", "resize", "scroll",
                                    "unload", "hashchange", "popstate"]);
    const eventName = type => String(type).replace(/^on/i, "").toLowerCase();
    const quirks = () => !(g.document && g.document.doctype);
    const isEventNode = o => o === g || (o !== null && typeof o === "object" && typeof o.nodeType === "number" &&
                                         typeof o.addEventListener === "function");
    const eventOwner = (target, type) => target !== g && target.nodeType === 1 && BODY_TO_WINDOW.has(type) &&
                                         /^(body|frameset)$/.test(target.localName) ? g : target;
    const hubs = new WeakMap();
    const sources = new WeakMap();
    const settle = (event, result) => {
        if (typeof result === "string" && event.type === "beforeunload") {
            try { event.returnValue = result; } catch (e) {}
        }
        if ((result === false || event.returnValue === false) && event.cancelable)
            event.preventDefault();
    };
    const handlerOf = (target, hub, type) => {
        if (target === g) {
            const own = Object.getOwnPropertyDescriptor(g, "on" + type);
            if (own && "value" in own)
                return own.value;
        }
        return hub ? hub.handler : null;
    };
    const runHub = (target, hub, type, event) => {
        const previous = g.event;
        g.event = event;
        try {
            const handler = handlerOf(target, hub, type);
            if (typeof handler === "function") {
                let result;
                try { result = handlers.has(handler) && quirks() ? handler.call(target) : handler.call(target, event); }
                catch (e) { N.report("on" + type + ": " + e); }
                settle(event, result);
            }
            for (const fn of quirks() ? hub.attached.slice().reverse() : hub.attached.slice()) {
                if (event._stopImmediatePropagationFlag)
                    break;
                let result;
                try { result = fn.call(g, event); }
                catch (e) { N.report("attachEvent " + type + ": " + e); }
                settle(event, result);
            }
        } finally {
            g.event = previous;
        }
    };
    const hubFor = (target, type, create) => {
        let byType = hubs.get(target);
        let hub = byType && byType.get(type);
        if (hub || !create)
            return hub || null;
        if (typeof target.addEventListener !== "function")
            return null;
        if (!byType) { byType = new Map(); hubs.set(target, byType); }
        hub = { handler: null, attached: [] };
        byType.set(type, hub);
        target.addEventListener(type, event => runHub(target, hub, type, event));
        return hub;
    };
    const getHandler = (target, type) => {
        const self = eventOwner(target, type);
        const handler = handlerOf(self, hubFor(self, type, false), type);
        return handler === undefined ? null : handler;
    };
    const setHandler = (target, type, value) => {
        const self = eventOwner(target, type);
        const handler = typeof value === "function" || (typeof value === "string" && quirks()) ? value : null;
        const own = self === g ? Object.getOwnPropertyDescriptor(g, "on" + type) : null;
        if (own && "value" in own) {
            g["on" + type] = handler;
            return;
        }
        if (handler === null) {
            const hub = hubFor(self, type, false);
            if (hub) hub.handler = null;
            return;
        }
        const hub = hubFor(self, type, true);
        if (hub) hub.handler = handler;
    };
    const handlerAccessors = (object, names, self) => {
        for (const type of names) {
            try {
                Object.defineProperty(object, "on" + type, { configurable: true, enumerable: true,
                    get() { return getHandler(self || this, type); },
                    set(v) { setHandler(self || this, type, v); } });
            } catch (e) {}
        }
    };
    const ieEvent = (type, fields) => {
        const flags = type in EVENTS ? EVENTS[type] : 3;
        const init = { bubbles: !!(flags & 1), cancelable: !!(flags & 2) };
        const Kind = (/^(click|dblclick|contextmenu|mouse|drag|drop)/.test(type) && g.MouseEvent) ||
                     (/^key/.test(type) && g.KeyboardEvent) || g.Event;
        let event;
        try { event = new Kind(type, init); } catch (e) { event = new g.Event(type, init); }
        for (const key of Object.keys(fields || {})) {
            try { Object.defineProperty(event, key, { configurable: true, enumerable: true, writable: true, value: fields[key] }); } catch (e) {}
        }
        try {
            Object.defineProperty(event, "srcElement", { configurable: true, enumerable: true,
                get: () => sources.has(event) ? sources.get(event) : (event.target && event.target.nodeType ? event.target : null) });
        } catch (e) {}
        return event;
    };
    const dispatchIE = (target, event) => {
        if (!target || typeof target.dispatchEvent !== "function")
            return true;
        if (!sources.has(event))
            sources.set(event, target !== g && target.nodeType ? target : null);
        const previous = g.event;
        g.event = event;
        try { return target.dispatchEvent(event); }
        finally { g.event = previous; }
    };
    const fireDocument = type => {
        try { if (g.document) dispatchIE(g.document, ieEvent(type, {})); }
        catch (e) { N.report(type + ": " + e); }
    };
    const attachEvent = function (type, handler) {
        if (typeof handler !== "function")
            return false;
        const hub = hubFor(this, eventName(type), true);
        if (hub && !hub.attached.includes(handler))
            hub.attached.push(handler);
        return true;
    };
    const detachEvent = function (type, handler) {
        const hub = hubFor(this, eventName(type), false);
        const index = hub ? hub.attached.indexOf(handler) : -1;
        if (index >= 0)
            hub.attached.splice(index, 1);
    };

    if (!g.Intl) {
        g.Intl = {
            NumberFormat: class { constructor(l, o = {}) { this.max = o.maximumFractionDigits ?? 3; } format(n) { return String(+Number(n).toFixed(this.max)); } resolvedOptions() { return { locale: "en-US" }; } },
            DateTimeFormat: class { format(d) { return new Date(d ?? Date.now()).toISOString(); } resolvedOptions() { return { timeZone: "UTC", locale: "en-US" }; } },
            Collator: class { compare(a, b) { return a < b ? -1 : a > b ? 1 : 0; } },
            PluralRules: class { select(n) { return n === 1 ? "one" : "other"; } },
        };
    }
    if (!g.TextEncoder) {
        g.TextEncoder = class { encode(s = "") { const u = unescape(encodeURIComponent(s)); return Uint8Array.from(u, c => c.charCodeAt(0)); } };
        g.TextDecoder = class { decode(b) { return b ? decodeURIComponent(escape(String.fromCharCode(...new Uint8Array(b)))) : ""; } };
    }

    const timers = new Map();
    let nextTimer = 1;
    const addTimer = (fn, ms, args, repeat) => {
        const id = nextTimer++;
        timers.set(id, { fn, args, repeat, ms: Math.max(+ms || 0, repeat ? 10 : 0) });
        N.setTimer(id, timers.get(id).ms);
        return id;
    };
    g.setTimeout = (fn, ms, ...args) => addTimer(fn, ms, args, false);
    g.setInterval = (fn, ms, ...args) => addTimer(fn, ms, args, true);
    g.clearTimeout = g.clearInterval = id => { if (timers.delete(id)) N.clearTimer(id); };
    g.requestAnimationFrame = fn => g.setTimeout(() => fn(Date.now()), 16);
    g.cancelAnimationFrame = g.clearTimeout;
    g.requestIdleCallback = fn => g.setTimeout(() => fn({ didTimeout: false, timeRemaining: () => 10 }), 1);
    g.cancelIdleCallback = g.clearTimeout;
    if (!g.queueMicrotask)
        g.queueMicrotask = fn => Promise.resolve().then(fn);
    g.__lntFire = id => {
        const timer = timers.get(id);
        if (!timer)
            return;
        if (timer.repeat)
            N.setTimer(id, timer.ms);
        else
            timers.delete(id);
        try {
            typeof timer.fn === "function" ? timer.fn(...timer.args) : (0, eval)(String(timer.fn));
        } catch (e) {
            N.report("timer: " + e + "\n" + (e && e.stack || ""));
        }
    };

    let pageUrl = null;
    let inPlaceActive = false;
    g.__lntInPlace = active => { inPlaceActive = !!active; };
    let shownTitle = "", blankPage = false;
    const noteTitle = () => {
        let title = "";
        try { title = String(g.document.title || ""); } catch (e) {}
        if (title && title !== shownTitle)
            N.state("title");
        shownTitle = title;
    };
    const setReadyState = state => {
        const changed = !!g.document && g.document.readyState !== state;
        try { Object.defineProperty(g.document, "readyState", { configurable: true, writable: true, value: state }); } catch (e) {}
        N.state(state);
        if (changed)
            fireDocument("readystatechange");
    };
    const resolve = href => { try { return new URL(href, document.baseURI || pageUrl.href).href; } catch (e) { return null; } };
    const sameDocument = url => url.split("#")[0] === pageUrl.href.split("#")[0];
    let entries = [];
    let index = 0;
    const fireWindow = (type, fields) => {
        const event = ieEvent(type, fields);
        dispatchIE(g, event);
        return event;
    };
    const moveTo = (url, push, state) => {
        const old = pageUrl.href;
        pageUrl = new URL(url);
        if (push) {
            entries.splice(index + 1);
            entries.push({ url: pageUrl.href, state });
            index = entries.length - 1;
        } else {
            entries[index] = { url: pageUrl.href, state };
        }
        return old;
    };
    const setHash = value => {
        const next = new URL(pageUrl.href);
        next.hash = value;
        if (next.href === pageUrl.href)
            return;
        const old = moveTo(next.href, true, null), now = pageUrl.href;
        g.setTimeout(() => fireWindow("hashchange", { oldURL: old, newURL: now }), 0);
    };
    const go = (href, method = "GET", body = null, type = null) => {
        const target = resolve(href);
        if (!target || !(/^https?:/i.test(target) || (/^file:/i.test(target) && /^(file|about):/i.test(pageUrl.href))))
            return;
        if (method === "GET" && target.includes("#") && sameDocument(target)) {
            setHash(new URL(target).hash);
            return;
        }
        N.navigate(target, method, body, type);
    };

    g.__lntHostTarget = (o, href) => {
        const target = o === g.location ? resolve(String(href)) : null;
        return target ? (target.includes("#") && sameDocument(target) ? "#" : "N") + target : null;
    };

    g.__lntLoad = (html, url, info) => {
        pageUrl = new URL(url);
        loadInfo = info || {};
        inPlaceActive = !!loadInfo.inPlaceActive;
        windowState = { opener: null, status: "", defaultStatus: "" };
        const dom = __lntParseHTML(html);
        const window = dom.window;
        const document = dom.document;
        blankPage = !html;
        if (blankPage) {
            let proto = Object.getPrototypeOf(document), title = null;
            while (proto && !(title = Object.getOwnPropertyDescriptor(proto, "title")))
                proto = Object.getPrototypeOf(proto);
            if (title && title.get && title.set)
                Object.defineProperty(document, "title", { configurable: true,
                    get: () => document.documentElement ? title.get.call(document) : "",
                    set: value => {
                        if (!document.documentElement)
                            document.appendChild(document.createElement("html")).appendChild(document.createElement("head"));
                        title.set.call(document, value);
                    } });
        }
        if (blankPage)
            Object.defineProperty(document, "body", { configurable: true, get: () => document.documentElement &&
                [...document.documentElement.children].find(e => e.localName === "body" || e.localName === "frameset") || null });
        if (blankPage && document.body)
            document.body.remove();

        g.window = g; g.self = g; g.top = g; g.parent = g; g.frames = g;
        Object.defineProperty(g, "length", { configurable: true, get: () => frameList().length, set: () => {} });
        for (const name of ["opener", "status", "defaultStatus"])
            Object.defineProperty(g, name, { configurable: true, get: () => windowState[name], set: v => { windowState[name] = v; } });
        g.document = document;
        for (const name of ["Node", "Element", "HTMLElement", "HTMLInputElement", "HTMLSelectElement", "HTMLTextAreaElement",
                            "HTMLButtonElement", "HTMLAnchorElement", "HTMLFormElement", "Event", "CustomEvent", "KeyboardEvent",
                            "MouseEvent", "InputEvent", "FocusEvent", "UIEvent", "DocumentFragment", "Text", "Comment",
                            "NodeList", "HTMLCollection", "DOMParser", "CSSStyleDeclaration", "EventTarget", "customElements",
                            "HTMLTemplateElement", "Range", "SVGElement", "XMLSerializer", "MutationObserver", "Image",
                            "HTMLImageElement", "HTMLScriptElement", "ShadowRoot", "HTMLDivElement", "HTMLSpanElement"]) {
            try { if (window[name] !== undefined && g[name] === undefined) g[name] = window[name]; } catch (e) {}
        }
        if (!g.MouseEvent && g.Event)
            g.MouseEvent = class extends g.Event {};
        if (!g.MutationObserver)
            g.MutationObserver = class { observe() {} disconnect() {} takeRecords() { return []; } };
        if (!g.IntersectionObserver)
            g.IntersectionObserver = class { observe() {} unobserve() {} disconnect() {} };
        if (!g.ResizeObserver)
            g.ResizeObserver = class { observe() {} unobserve() {} disconnect() {} };

        const location = {
            get href() { return pageUrl.href; }, set href(v) { go(v); },
            get protocol() { return pageUrl.protocol; }, set protocol(v) { goPart("protocol", v); },
            get host() { return pageUrl.host; }, set host(v) { goPart("host", v); },
            get hostname() { return pageUrl.hostname; }, set hostname(v) { goPart("hostname", v); },
            get port() { return pageUrl.port; }, set port(v) { goPart("port", v); },
            get pathname() { return pageUrl.pathname; }, set pathname(v) { goPart("pathname", v); },
            get search() { return pageUrl.search; }, set search(v) { goPart("search", v); },
            get hash() { return pageUrl.hash; }, set hash(v) { setHash(String(v)); },
            get origin() { return pageUrl.origin; },
            assign(v) { go(v); }, replace(v) { go(v); }, reload() { go(pageUrl.href); }, toString() { return pageUrl.href; },
        };
        Object.defineProperty(g, "location", { configurable: true, get: () => location, set: v => go(v) });
        try { Object.defineProperty(document, "location", { configurable: true, get: () => location, set: v => go(v) }); } catch (e) {}
        try { Object.defineProperty(document, "URL", { configurable: true, get: () => pageUrl.href }); } catch (e) {}
        try { Object.defineProperty(document, "documentURI", { configurable: true, get: () => pageUrl.href }); } catch (e) {}
        try {
            Object.defineProperty(document, "baseURI", { configurable: true, get: () => {
                const base = document.querySelector("base[href]");
                return base ? new URL(base.getAttribute("href"), pageUrl.href).href : pageUrl.href;
            } });
        } catch (e) {}
        try { Object.defineProperty(document, "cookie", { configurable: true, get: cookieText, set: setCookie }); } catch (e) {}
        try { Object.defineProperty(document, "readyState", { configurable: true, writable: true, value: blankPage ? "uninitialized" : "loading" }); } catch (e) {}
        if (!document.implementation) {
            Object.defineProperty(document, "implementation", { configurable: true, value: {
                createHTMLDocument(title = "") { return __lntParseHTML("<!doctype html><html><head><title>" + title + "</title></head><body></body></html>").document; },
                hasFeature() { return true; },
            } });
        }

        Object.defineProperty(g, "navigator", { configurable: true, writable: true, value: {
            userAgent: N.userAgent, language: N.language, languages: [N.language], cookieEnabled: true,
            platform: "Win32", onLine: true, vendor: "", maxTouchPoints: 0, hardwareConcurrency: 4,
            sendBeacon: () => true,
        } });
        const store = () => { const m = new Map(); return { getItem: k => m.has(String(k)) ? m.get(String(k)) : null,
            setItem: (k, v) => void m.set(String(k), String(v)), removeItem: k => void m.delete(String(k)), clear: () => m.clear(),
            key: i => [...m.keys()][i] ?? null, get length() { return m.size; } }; };
        g.localStorage = store();
        g.sessionStorage = store();
        entries = [{ url: pageUrl.href, state: null }];
        index = 0;
        const traverse = delta => {
            const target = index + delta;
            if (!delta || target < 0 || target >= entries.length)
                return;
            if (!sameDocument(entries[target].url)) {
                index = target;
                N.navigate(entries[target].url, "GET", null, null);
                return;
            }
            const old = pageUrl.href;
            index = target;
            pageUrl = new URL(entries[target].url);
            const now = pageUrl.href, state = entries[target].state;
            g.setTimeout(() => {
                fireWindow("popstate", { state });
                if (old.split("#")[1] !== now.split("#")[1])
                    fireWindow("hashchange", { oldURL: old, newURL: now });
            }, 0);
        };
        const historyUrl = url => {
            const target = url == null ? pageUrl.href : resolve(url);
            return target && new URL(target).origin === pageUrl.origin ? target : null;
        };
        g.history = {
            get length() { return entries.length; },
            get state() { return entries[index].state; },
            scrollRestoration: "auto",
            pushState(state, title, url) { const target = historyUrl(url); if (target) moveTo(target, true, state); },
            replaceState(state, title, url) { const target = historyUrl(url); if (target) moveTo(target, false, state); },
            back() { traverse(-1); },
            forward() { traverse(1); },
            go(delta) { traverse(Math.trunc(+delta || 0)); },
        };
        g.screen = { width: N.screenWidth, height: N.screenHeight, availWidth: N.screenWidth, availHeight: N.screenHeight, colorDepth: 24, pixelDepth: 24 };
        g.innerWidth = N.viewportWidth; g.innerHeight = N.viewportHeight; g.outerWidth = N.viewportWidth; g.outerHeight = N.viewportHeight;
        g.devicePixelRatio = 1;
        for (const [name, axis] of [["pageXOffset", 0], ["scrollX", 0], ["pageYOffset", 1], ["scrollY", 1]])
            Object.defineProperty(g, name, { configurable: true, get: () => N.scroll()[axis], set: () => {} });
        g.getComputedStyle = el => new Proxy({ getPropertyValue: name => (el && el.style && el.style.getPropertyValue) ? el.style.getPropertyValue(name) || "" : "" },
                                             { get: (t, k) => k in t ? t[k] : (el && el.style && el.style[k]) || "" });
        g.matchMedia = q => ({ matches: false, media: q, onchange: null, addListener() {}, removeListener() {}, addEventListener() {}, removeEventListener() {} });
        const scrollPair = (x, y) => x !== null && typeof x === "object" ? [x.left, x.top] : [x, y];
        g.scrollTo = g.scroll = (x, y) => {
            const [left, top] = scrollPair(x, y), [cx, cy] = N.scroll();
            N.scroll(left === undefined ? cx : +left || 0, top === undefined ? cy : +top || 0);
        };
        g.scrollBy = (x, y) => {
            const [left, top] = scrollPair(x, y), [cx, cy] = N.scroll();
            N.scroll(cx + (+left || 0), cy + (+top || 0));
        };
        g.focus = g.blur = () => {};
        g.alert = () => {};
        g.confirm = message => !!N.dialog("confirm", message === undefined ? "" : String(message), null);
        g.prompt = (message, initial) => N.dialog("prompt", message === undefined ? "" : String(message),
                                                  initial === undefined || initial === null ? null : String(initial));
        g.open = href => { go(href); return null; };
        g.close = () => { if (loadInfo.dialog) N.close(); };
        g.showModalDialog = showModalDialog;
        if (loadInfo.dialog) {
            g.dialogArguments = loadInfo.dialogArguments;
            g.returnValue = undefined;
        }
        g.print = () => {};
        g.addEventListener = (...a) => window.addEventListener(...a);
        g.removeEventListener = (...a) => window.removeEventListener(...a);
        g.dispatchEvent = e => window.dispatchEvent(e);
        g.CSS = { supports: () => false, escape: s => String(s).replace(/[^\w-]/g, c => "\\" + c) };
        g.crypto = { getRandomValues: a => { for (let i = 0; i < a.length; i++) a[i] = Math.floor(Math.random() * 256); return a; },
                     randomUUID: () => "10000000-1000-4000-8000-100000000000".replace(/[018]/g, c => (c ^ Math.random() * 16 >> c / 4).toString(16)) };
        const start = Date.now();
        const timing = { toString: () => "[object PerformanceTiming]" };
        for (const name of ["navigationStart", "unloadEventStart", "unloadEventEnd", "redirectStart", "redirectEnd", "fetchStart",
                            "domainLookupStart", "domainLookupEnd", "connectStart", "connectEnd", "requestStart", "responseStart",
                            "responseEnd", "domLoading", "domInteractive", "domContentLoadedEventStart", "domContentLoadedEventEnd",
                            "domComplete", "loadEventStart", "loadEventEnd", "msFirstPaint"])
            timing[name] = 0;
        for (const name of ["navigationStart", "fetchStart", "domainLookupStart", "domainLookupEnd", "connectStart", "connectEnd",
                            "requestStart", "responseStart", "responseEnd", "domLoading"])
            timing[name] = start;
        const navigation = { type: Number(loadInfo.navigationType) || 0, redirectCount: 0, toString: () => "[object PerformanceNavigation]" };
        g.performance = { now: () => Date.now() - start, timing, navigation, mark() {}, measure() {}, getEntriesByName: () => [],
                          toString: () => "[object Performance]" };
        g.__lntTiming = state => {
            const now = Date.now();
            if (state === "interactive" && !timing.domInteractive)
                timing.domInteractive = timing.domContentLoadedEventStart = timing.domContentLoadedEventEnd = now;
            else if (state === "complete" && !timing.domComplete)
                timing.domComplete = timing.loadEventStart = timing.loadEventEnd = timing.msFirstPaint = now;
        };

        const E = window.Element && window.Element.prototype;
        if (E) {
            if (!E.getBoundingClientRect) E.getBoundingClientRect = () => ({ x: 0, y: 0, top: 0, left: 0, right: 100, bottom: 20, width: 100, height: 20 });
            if (!E.getClientRects) E.getClientRects = function () { return [this.getBoundingClientRect()]; };
            E.scrollIntoView = function (alignTop) { scrollToElement(this, alignTop); };
            if (!E.focus) E.focus = () => {};
            if (!E.blur) E.blur = () => {};
            for (const name of ["querySelector", "querySelectorAll", "matches", "closest"]) {
                const original = E[name];
                if (original) E[name] = function (selector) { return original.call(this, String(selector)); };
            }
        }
        for (const name of ["querySelector", "querySelectorAll"]) {
            const original = document[name];
            if (original) document[name] = function (selector) { return original.call(this, String(selector)); };
        }
        for (const owner of [E, document]) {
            const original = owner && owner.getElementsByTagName;
            if (original) {
                owner.getElementsByTagName = function (name) {
                    return String(name) === "*" ? this.querySelectorAll("*") : original.call(this, name);
                };
            }
        }
        let T = window.EventTarget && window.EventTarget.prototype;
        for (let p = Object.getPrototypeOf(document); !T && p; p = Object.getPrototypeOf(p))
            if (Object.prototype.hasOwnProperty.call(p, "addEventListener"))
                T = p;
        if (T && !T.attachEvent) {
            Object.defineProperty(T, "attachEvent", { configurable: true, writable: true, value: attachEvent });
            Object.defineProperty(T, "detachEvent", { configurable: true, writable: true, value: detachEvent });
        }
        g.attachEvent = function (type, handler) { return attachEvent.call(g, type, handler); };
        g.detachEvent = function (type, handler) { detachEvent.call(g, type, handler); };
        handlerAccessors(g, WINDOW_EVENTS, g);
        for (const type of WINDOW_EVENTS)
            hubFor(g, type, true);
        handlerAccessors(document, Object.keys(EVENTS), null);
        if (window.HTMLElement && window.HTMLElement.prototype)
            handlerAccessors(window.HTMLElement.prototype, Object.keys(EVENTS), null);
        const H = window.HTMLElement && window.HTMLElement.prototype;
        if (H) {
            for (const [name, field] of [["offsetWidth", "width"], ["offsetHeight", "height"], ["offsetTop", "top"],
                                         ["offsetLeft", "left"], ["offsetParent", "parent"]])
                Object.defineProperty(H, name, { configurable: true, get() { return layoutOf(this)[field]; } });
            for (const [name, value] of [["clientWidth", 100], ["clientHeight", 20], ["scrollHeight", 20], ["scrollWidth", 100]]) {
                if (!(name in H)) Object.defineProperty(H, name, { configurable: true, get() { return this.hasAttribute && this.hasAttribute("hidden") ? 0 : value; } });
            }
        }

        const valid = el => {
            if (el.disabled || el.type === "hidden" || el.localName === "button")
                return true;
            if (el.hasAttribute("required")) {
                if (el.type === "checkbox" || el.type === "radio") { if (!el.checked) return false; }
                else if (!String(el.value ?? "").length) return false;
            }
            if (el.type === "email" && el.value && !/^[^@\s]+@[^@\s]+\.[^@\s]+$/.test(el.value))
                return false;
            if (el.hasAttribute("pattern") && el.value) {
                try { if (!new RegExp("^(?:" + el.getAttribute("pattern") + ")$").test(el.value)) return false; } catch (e) {}
            }
            return !el.__lntCustomError;
        };
        const controls = form => [...form.querySelectorAll("input,select,textarea,button")];
        if (H) {
            H.checkValidity = function () { return this.localName === "form" ? controls(this).every(valid) : valid(this); };
            H.reportValidity = H.checkValidity;
            H.setCustomValidity = function (message) { this.__lntCustomError = !!message; };
            Object.defineProperty(H, "validity", { configurable: true, get() { const ok = valid(this); return { valid: ok, valueMissing: !ok }; } });
            Object.defineProperty(H, "willValidate", { configurable: true, get() { return true; } });
            H.click = function () { activate(this); };
            H.submit = function () { if (this.localName === "form") send(this, null); };
            H.requestSubmit = function (submitter) { if (this.localName === "form") submitForm(this, submitter || null); };
            H.reset = function () {};
            const F = Object.getPrototypeOf(document.createElement("form"));
            const attr = (name, read) => Object.defineProperty(F, name, { configurable: true,
                get() { return read(this.getAttribute(name), this); }, set(v) { this.setAttribute(name, String(v)); } });
            attr("method", v => (v || "").toLowerCase() === "post" ? "post" : "get");
            attr("action", v => v === null ? pageUrl.href : (resolve(v) || v));
            attr("enctype", v => /^(multipart\/form-data|text\/plain)$/i.test(v || "") ? v.toLowerCase() : "application/x-www-form-urlencoded");
            attr("target", v => v || "");
            attr("name", v => v || "");
        }
        for (const form of document.querySelectorAll("form"))
            Object.defineProperty(form, "elements", { configurable: true, get() { return controls(this); } });

        g.XMLHttpRequest = class {
            constructor() { this.readyState = 0; this.status = 0; this.statusText = ""; this.responseText = ""; this.response = "";
                            this.responseType = ""; this.withCredentials = false; this._headers = []; this.upload = { addEventListener() {} }; this._listeners = {}; }
            open(method, url, async = true) { this.method = String(method).toUpperCase(); this.url = resolve(url); this.async = async !== false; this.readyState = 1; }
            setRequestHeader(name, value) { this._headers.push(name + ": " + value); }
            overrideMimeType() {}
            getAllResponseHeaders() { return this._responseHeaders || ""; }
            getResponseHeader(name) {
                const m = (this._responseHeaders || "").match(new RegExp("^" + name.replace(/[^\w-]/g, "") + ":\\s*(.*)$", "im"));
                return m ? m[1].trim() : null;
            }
            addEventListener(type, fn) { (this._listeners[type] = this._listeners[type] || []).push(fn); }
            removeEventListener(type, fn) { this._listeners[type] = (this._listeners[type] || []).filter(f => f !== fn); }
            _emit(type) {
                const event = { type, target: this, currentTarget: this, lengthComputable: false, loaded: 0, total: 0 };
                try { if (typeof this["on" + type] === "function") this["on" + type](event); } catch (e) { N.report("xhr " + type + ": " + e); }
                for (const fn of this._listeners[type] || []) { try { fn.call(this, event); } catch (e) { N.report("xhr " + type + ": " + e); } }
            }
            abort() { this._aborted = true; }
            send(body = null) {
                const run = () => {
                    if (this._aborted) return;
                    if (body != null && !this._headers.some(h => /^content-type:/i.test(h)))
                        this._headers.push("Content-Type: text/plain;charset=UTF-8");
                    const result = this.url ? N.request(this.method, this.url, this._headers.join("\r\n"), body == null ? null : String(body)) : null;
                    if (!result) {
                        this.readyState = 4; this._emit("readystatechange"); this._emit("error"); this._emit("loadend");
                        return;
                    }
                    this.status = result.status; this.statusText = String(result.status); this._responseHeaders = result.headers;
                    this.responseText = result.body;
                    this.responseURL = this.url;
                    if (this.responseType === "json") { try { this.response = JSON.parse(result.body); } catch (e) { this.response = null; } }
                    else this.response = result.body;
                    this.readyState = 4;
                    this._emit("readystatechange"); this._emit("load"); this._emit("loadend");
                };
                if (this.async) g.setTimeout(run, 0); else run();
            }
        };
        g.fetch = (input, init = {}) => new Promise((ok, fail) => g.setTimeout(() => {
            const url = resolve(typeof input === "string" ? input : input.url);
            const headers = [];
            const h = init.headers || {};
            if (typeof h.forEach === "function") h.forEach((v, k) => headers.push(k + ": " + v)); else for (const k in h) headers.push(k + ": " + h[k]);
            if (init.body != null && !headers.some(h => /^content-type:/i.test(h)))
                headers.push("Content-Type: text/plain;charset=UTF-8");
            const result = url ? N.request((init.method || "GET").toUpperCase(), url, headers.join("\r\n"), init.body == null ? null : String(init.body)) : null;
            if (!result) return fail(new TypeError("Failed to fetch"));
            ok({ ok: result.status >= 200 && result.status < 300, status: result.status, statusText: String(result.status), url,
                 headers: { get: name => { const m = result.headers.match(new RegExp("^" + name + ":\\s*(.*)$", "im")); return m ? m[1].trim() : null; } },
                 text: async () => result.body, json: async () => JSON.parse(result.body), clone() { return this; } });
        }, 0));
        g.FormData = class {
            constructor(form) { this.entries_ = form ? pairs(form, null) : []; }
            append(k, v) { this.entries_.push([String(k), String(v)]); }
            set(k, v) { this.delete(k); this.append(k, v); }
            get(k) { const e = this.entries_.find(p => p[0] === k); return e ? e[1] : null; }
            getAll(k) { return this.entries_.filter(p => p[0] === k).map(p => p[1]); }
            has(k) { return this.entries_.some(p => p[0] === k); }
            delete(k) { this.entries_ = this.entries_.filter(p => p[0] !== k); }
            entries() { return this.entries_[Symbol.iterator](); }
            [Symbol.iterator]() { return this.entries(); }
            forEach(fn) { this.entries_.forEach(p => fn(p[1], p[0], this)); }
            toString() { return new URLSearchParams(this.entries_).toString(); }
        };

        let current = null;
        try { Object.defineProperty(document, "currentScript", { configurable: true, get: () => current }); } catch (e) {}
        try {
            Object.defineProperty(document, "forms", { configurable: true, get: () => [...document.querySelectorAll("form")] });
        } catch (e) {}
        for (const form of document.querySelectorAll("form")) {
            for (const control of controls(form)) {
                for (const key of [control.getAttribute("name"), control.getAttribute("id")]) {
                    if (key && !(key in form))
                        Object.defineProperty(form, key, { configurable: true, get: () => control });
                }
            }
        }
        for (const el of document.querySelectorAll("*")) {
            for (const attr of [...(el.attributes || [])]) {
                if (!/^on[a-z]+$/.test(attr.name))
                    continue;
                const code = attr.value;
                let compiled = null;
                setHandler(el, attr.name.slice(2), function (event) {
                    if (!compiled)
                        compiled = new Function("event", code);
                    return compiled.call(this, event);
                });
            }
        }
        let stream = null, parsing = false;
        const fill = markup => {
            const full = /<(html|head|body)[\s>]/i.test(markup) ? markup : "<html><head></head><body>" + markup + "</body></html>";
            const parsed = __lntParseHTML(full).document;
            let root = document.documentElement;
            if (!root)
                root = document.appendChild(document.createElement("html"));
            root.innerHTML = parsed.documentElement ? parsed.documentElement.innerHTML : "";
        };
        const open = function () {
            stream = "";
            fill("");
            setReadyState("loading");
            return document;
        };
        const write = function (...parts) {
            const text = parts.map(String).join("");
            if (stream === null && parsing) {
                const box = document.createElement("div");
                box.innerHTML = text;
                let marker = current && current.parentNode ? current.lntWriteMarker : null;
                if (current && current.parentNode && !marker) {
                    marker = document.createTextNode("");
                    current.parentNode.insertBefore(marker, current.nextSibling);
                    current.lntWriteMarker = marker;
                }
                for (const node of [...box.childNodes]) {
                    if (marker)
                        marker.parentNode.insertBefore(node, marker);
                    else if (document.body)
                        document.body.appendChild(node);
                }
                return;
            }
            if (stream === null)
                open();
            stream += text;
            fill(stream);
            noteTitle();
            N.state("written");
        };
        const close = function () {
            if (stream === null)
                return;
            stream = null;
            setReadyState("complete");
            try { fireWindow("load"); } catch (e) { N.report("load: " + e); }
        };
        g.__lntInteractive = () => { if (stream !== null && document.readyState === "loading") setReadyState("interactive"); };
        for (const [name, fn] of [["open", open], ["write", write], ["writeln", (...parts) => write(...parts, "\n")], ["close", close]])
            Object.defineProperty(document, name, { configurable: true, writable: true, value: fn });
        g.__lntRunScripts = () => {
            parsing = true;
            for (const script of [...document.querySelectorAll("script")]) {
                const type = (script.getAttribute("type") || "").trim().toLowerCase();
                if (type && !/^(text|application)\/(x-)?(javascript|ecmascript)$/.test(type))
                    continue;
                const src = script.getAttribute("src");
                const name = src ? resolve(src) : pageUrl.href;
                const code = src ? (name ? N.fetch(name) : null) : script.textContent;
                if (code == null) {
                    N.report("script not loaded: " + src);
                    continue;
                }
                current = script;
                N.evalScript(code, name);
            }
            current = null;
            parsing = false;
        };
        return true;
    };

    const pairs = (form, submitter) => {
        const result = [];
        for (const el of form.querySelectorAll("input,select,textarea,button")) {
            const name = el.getAttribute("name");
            if (!name || el.disabled || el.hasAttribute("disabled"))
                continue;
            const tag = el.localName, type = (el.getAttribute("type") || (tag === "button" ? "submit" : "text")).toLowerCase();
            if (tag === "button" || type === "submit" || type === "button" || type === "reset" || type === "image") {
                if (el === submitter && (type === "submit" || type === "image")) {
                    if (type === "image") { result.push([name + ".x", "0"], [name + ".y", "0"]); }
                    else result.push([name, el.getAttribute("value") || ""]);
                }
                continue;
            }
            if (type === "checkbox" || type === "radio") { if (el.checked) result.push([name, el.getAttribute("value") ?? "on"]); continue; }
            if (type === "file") continue;
            if (tag === "select") {
                const options = [...el.querySelectorAll("option")];
                const chosen = options.filter(o => o.selected || o.hasAttribute("selected"));
                for (const o of (chosen.length ? chosen : options.slice(0, 1))) result.push([name, o.getAttribute("value") ?? o.textContent]);
                continue;
            }
            result.push([name, tag === "textarea" ? el.value ?? el.textContent : (el.value ?? el.getAttribute("value") ?? "")]);
        }
        return result;
    };

    const send = (form, submitter) => {
        const method = ((submitter && submitter.getAttribute("formmethod")) || form.getAttribute("method") || "get").toLowerCase();
        const action = resolve((submitter && submitter.getAttribute("formaction")) || form.getAttribute("action") || pageUrl.href);
        const body = new URLSearchParams(pairs(form, submitter)).toString();
        if (!action)
            return;
        if (method === "post")
            go(action, "POST", body, "application/x-www-form-urlencoded");
        else
            go(action.replace(/[?#].*$/, "") + "?" + body);
    };

    const submitForm = (form, submitter) => {
        const novalidate = form.hasAttribute("novalidate") || (submitter && submitter.hasAttribute("formnovalidate"));
        if (!novalidate && !form.checkValidity())
            return;
        const event = new Event("submit", { bubbles: true, cancelable: true });
        try { Object.defineProperty(event, "submitter", { value: submitter }); } catch (e) {}
        if (dispatchIE(form, event))
            send(form, submitter);
    };

    const fire = (el, type) => dispatchIE(el, ieEvent(type, {}));

    const disabledControl = el => !!el && /^(button|input|select|textarea)$/.test(el.localName) &&
                                   (el.disabled === true || el.hasAttribute("disabled"));
    const activate = (target, fields) => {
        if (disabledControl(target.closest("button,input,select,textarea")))
            return;
        const act = target.closest("a[href],button,input,label,select,textarea,summary");
        const type = act && act.localName === "input" ? (act.getAttribute("type") || "text").toLowerCase() : "";
        let previous;
        if (act && (type === "checkbox" || type === "radio")) {
            if (act.disabled) return;
            previous = act.checked;
            act.checked = type === "checkbox" ? !previous : true;
        }
        const click = ieEvent("click", fields || {});
        if (!dispatchIE(target, click)) {
            if (previous !== undefined) act.checked = previous;
            return;
        }
        if (!act) return;
        if (type === "checkbox" || type === "radio") {
            if (type === "radio" && act.checked && act.name) {
                const scope = act.form || act.closest("form") || document;
                for (const other of scope.querySelectorAll('input[type="radio"]'))
                    if (other !== act && other.getAttribute("name") === act.getAttribute("name")) other.checked = false;
            }
            fire(act, "input");
            fire(act, "change");
            return;
        }
        if (act.localName === "label") {
            const id = act.getAttribute("for");
            const control = id ? document.getElementById(id) : act.querySelector("input,select,textarea,button");
            if (control && !control.contains(target) && control !== target) activate(control);
            return;
        }
        if (act.localName === "a") {
            const href = act.getAttribute("href") || "";
            if (/^javascript:/i.test(href)) { try { (0, eval)(decodeURIComponent(href.slice(11))); } catch (e) { N.report("javascript: " + e); } }
            else if (href) go(href);
            return;
        }
        const form = act.form || act.closest("form");
        const kind = act.localName === "button" ? (act.getAttribute("type") || "submit").toLowerCase() : type;
        if (form && !act.disabled && (kind === "submit" || kind === "image"))
            submitForm(form, act);
    };

    const lntIds = new WeakMap();
    let rendered = new Map();
    const find = id => rendered.get(String(id)) || null;
    const sync = fields => {
        for (const f of fields || []) {
            const el = find(f.id);
            if (!el) continue;
            if ("value" in f && el.value !== f.value) el.value = f.value;
            if ("index" in f && el.localName === "select") {
                [...el.querySelectorAll("option")].forEach((o, i) => { o.selected = i === f.index; if (i === f.index) o.setAttribute("selected", ""); else o.removeAttribute("selected"); });
            }
        }
    };
    const keysOf = info => ({ shiftKey: !!(info.keys & 1), ctrlKey: !!(info.keys & 2), altKey: !!(info.keys & 4) });
    const mouseFields = (type, info, el, related) => {
        const legacy = quirks();
        const button = type === "click" || type === "dblclick" ? 0 : legacy ? info.button : ({ 1: 0, 2: 2, 4: 1 })[info.button] || 0;
        const out = /out$/.test(type);
        return Object.assign(keysOf(info), {
            clientX: info.x, clientY: info.y, x: info.x, y: info.y, offsetX: info.x, offsetY: info.y,
            screenX: info.screenX, screenY: info.screenY, pageX: info.x, pageY: info.y + info.top,
            button, relatedTarget: related, fromElement: out ? el : related, toElement: out ? related : el,
        });
    };
    const keyTarget = () => {
        const d = g.document;
        return d ? d.activeElement || d.body || d.documentElement || d : null;
    };
    g.__lntClick = (id, fields, change, info) => {
        sync(fields);
        const el = find(id);
        if (el) activate(el, info ? mouseFields("click", info, el, null) : {});
    };
    g.__lntMouse = (id, fields, change, info) => {
        const el = id ? find(id) : keyTarget();
        if (!el)
            return;
        if (info.type === "dragstart") {
            const source = typeof el.closest === "function" ? el.closest("a[href],img") : null;
            if (source)
                dispatchIE(source, ieEvent("dragstart", mouseFields("dragstart", info, source, null)));
            return;
        }
        const related = info.related ? find(info.related) : null;
        const done = dispatchIE(el, ieEvent(info.type, mouseFields(info.type, info, el, related)));
        if (info.type === "mousedown" && info.button === 1 && done && typeof el.closest === "function" &&
            !el.closest("input,select,textarea,button"))
            dispatchIE(el, ieEvent("selectstart", {}));
    };
    g.__lntKey = (id, fields, change, info) => {
        const el = (id && find(id)) || keyTarget();
        if (!el)
            return;
        dispatchIE(el, ieEvent(info.type, Object.assign(keysOf(info), { keyCode: info.code, which: info.code, charCode: info.type === "keypress" ? info.code : 0 })));
        if (info.type === "keydown" && info.code === 112)
            dispatchIE(el, ieEvent("help", keysOf(info)));
    };
    g.__lntWindowEvent = (id, fields, change, info) => {
        if (!g.document)
            return;
        if (info.type === "resize") {
            g.innerWidth = g.outerWidth = info.x;
            g.innerHeight = g.outerHeight = info.y;
        }
        fireWindow(info.type, {});
    };
    let unloaded = false;
    g.__lntBeforeUnload = () => {
        if (!g.document || unloaded)
            return null;
        const event = fireWindow("beforeunload", {});
        return typeof event.returnValue === "string" ? event.returnValue : event.defaultPrevented ? "" : null;
    };
    g.__lntUnload = () => {
        if (!g.document || unloaded)
            return;
        unloaded = true;
        fireWindow("unload", {});
    };
    g.__lntStop = () => fireDocument("stop");
    const accessKeyOf = el => String(el.getAttribute("accesskey") || "").charAt(0).toUpperCase();
    const accessKeyed = () => g.document && g.document.documentElement ? [...g.document.querySelectorAll("[accesskey]")] : [];
    g.__lntAccessKeys = () => [...new Set(accessKeyed().map(accessKeyOf).filter(k => k))].join("");
    g.__lntAccess = key => {
        const el = accessKeyed().find(e => accessKeyOf(e) === String(key).toUpperCase());
        if (!el)
            return false;
        if (typeof el.focus === "function")
            el.focus();
        activate(el);
        return true;
    };
    g.__lntInput = (id, fields, final) => {
        sync(fields);
        const el = find(id);
        if (el) { fire(el, "input"); if (final) fire(el, "change"); }
    };
    g.__lntImplicitSubmit = (id, fields) => {
        sync(fields);
        const el = find(id);
        const form = el && (el.form || el.closest("form"));
        if (!form) return;
        const submitter = [...form.querySelectorAll('button,input[type="submit"],input[type="image"]')]
            .find(b => b.localName !== "button" || (b.getAttribute("type") || "submit").toLowerCase() === "submit");
        if (submitter) activate(submitter); else submitForm(form, null);
    };
    g.__lntReady = () => {
        if (blankPage)
            return;
        noteTitle();
        setReadyState("interactive");
        fire(document, "DOMContentLoaded");
        const base = document.querySelector("base[href]");
        for (const link of [...document.querySelectorAll("link[href]")]) {
            if (/(^|\s)stylesheet(\s|$)/i.test(link.getAttribute("rel") || ""))
                N.stylesheet(link.getAttribute("href"), base ? base.getAttribute("href") : "");
        }
        setReadyState("complete");
        try { fireWindow("load"); } catch (e) { N.report("load: " + e); }
    };

    const MISSING = "lntweb-missing";
    const missing = () => { throw new Error(MISSING); };
    const failWith = status => { throw new Error("lntweb-hresult:" + (status >>> 0)); };
    const ELEMENT = ["IHTMLElement", "IHTMLElement2", "IHTMLElement3", "IHTMLElement4", "IHTMLElement5", "IHTMLElement6",
                     "IHTMLElement7", "IHTMLUniqueName", "IHTMLDOMNode", "IHTMLDOMNode2", "IHTMLDOMNode3",
                     "IElementSelector", "IElementTraversal", "IHTMLDatabinding", "IEventTarget"];
    const NODE = ["IHTMLDOMNode", "IHTMLDOMNode2", "IHTMLDOMNode3", "IEventTarget"];
    const TAGS = {
        a: ["IHTMLAnchorElement", "IHTMLAnchorElement2", "IHTMLAnchorElement3"],
        area: ["IHTMLAreaElement", "IHTMLAreaElement2"],
        body: ["IHTMLBodyElement", "IHTMLBodyElement2", "IHTMLTextContainer"],
        br: ["IHTMLBRElement"],
        button: ["IHTMLButtonElement", "IHTMLButtonElement2"],
        dd: ["IHTMLDDElement"], dl: ["IHTMLDListElement"], dt: ["IHTMLDTElement"],
        div: ["IHTMLDivElement", "IHTMLTextContainer"],
        embed: ["IHTMLEmbedElement", "IHTMLEmbedElement2"],
        fieldset: ["IHTMLFieldSetElement", "IHTMLFieldSetElement2"],
        font: ["IHTMLFontElement"],
        form: ["IHTMLFormElement", "IHTMLFormElement2", "IHTMLFormElement3"],
        frame: ["IHTMLFrameBase", "IHTMLFrameBase2", "IHTMLFrameBase3", "IHTMLFrameElement", "IHTMLFrameElement2", "IHTMLFrameElement3"],
        frameset: ["IHTMLFrameSetElement", "IHTMLFrameSetElement2", "IHTMLFrameSetElement3"],
        h1: ["IHTMLHeaderElement"], h2: ["IHTMLHeaderElement"], h3: ["IHTMLHeaderElement"],
        h4: ["IHTMLHeaderElement"], h5: ["IHTMLHeaderElement"], h6: ["IHTMLHeaderElement"],
        head: ["IHTMLHeadElement", "IHTMLHeadElement2"],
        hr: ["IHTMLHRElement"],
        html: ["IHTMLHtmlElement"],
        iframe: ["IHTMLFrameBase", "IHTMLFrameBase2", "IHTMLFrameBase3", "IHTMLIFrameElement", "IHTMLIFrameElement2", "IHTMLIFrameElement3", "IHTMLFrameElement3"],
        img: ["IHTMLImgElement", "IHTMLImgElement2", "IHTMLImgElement3", "IHTMLImgElement4"],
        input: ["IHTMLInputElement", "IHTMLInputElement2", "IHTMLInputElement3", "IHTMLInputTextElement", "IHTMLInputTextElement2", "IHTMLOptionButtonElement", "IHTMLInputButtonElement", "IHTMLInputFileElement", "IHTMLInputHiddenElement", "IHTMLInputImage"],
        label: ["IHTMLLabelElement", "IHTMLLabelElement2"],
        legend: ["IHTMLLegendElement", "IHTMLLegendElement2"],
        li: ["IHTMLLIElement"],
        link: ["IHTMLLinkElement", "IHTMLLinkElement2", "IHTMLLinkElement3", "IHTMLLinkElement4", "IHTMLLinkElement5"],
        map: ["IHTMLMapElement"],
        meta: ["IHTMLMetaElement", "IHTMLMetaElement2", "IHTMLMetaElement3"],
        object: ["IHTMLObjectElement", "IHTMLObjectElement2", "IHTMLObjectElement3", "IHTMLObjectElement4", "IHTMLObjectElement5"],
        ol: ["IHTMLOListElement", "IHTMLListElement2"], ul: ["IHTMLUListElement", "IHTMLListElement2"],
        option: ["IHTMLOptionElement", "IHTMLOptionElement3", "IHTMLOptionElement4"],
        p: ["IHTMLParaElement"],
        param: ["IHTMLParamElement", "IHTMLParamElement2"],
        pre: ["IHTMLPreElement", "IHTMLBlockElement", "IHTMLBlockElement2", "IHTMLBlockElement3"],
        blockquote: ["IHTMLBlockElement", "IHTMLBlockElement2", "IHTMLBlockElement3"],
        script: ["IHTMLScriptElement", "IHTMLScriptElement2", "IHTMLScriptElement3", "IHTMLScriptElement4"],
        select: ["IHTMLSelectElement", "IHTMLSelectElement2", "IHTMLSelectElement4", "IHTMLSelectElement5", "IHTMLSelectElement6"],
        span: ["IHTMLSpanElement"],
        style: ["IHTMLStyleElement", "IHTMLStyleElement2"],
        table: ["IHTMLTable", "IHTMLTable2", "IHTMLTable3", "IHTMLTable4"],
        caption: ["IHTMLTableCaption"],
        col: ["IHTMLTableCol", "IHTMLTableCol2", "IHTMLTableCol3"], colgroup: ["IHTMLTableCol", "IHTMLTableCol2", "IHTMLTableCol3"],
        tbody: ["IHTMLTableSection", "IHTMLTableSection2", "IHTMLTableSection3", "IHTMLTableSection4"],
        thead: ["IHTMLTableSection", "IHTMLTableSection2", "IHTMLTableSection3", "IHTMLTableSection4"],
        tfoot: ["IHTMLTableSection", "IHTMLTableSection2", "IHTMLTableSection3", "IHTMLTableSection4"],
        tr: ["IHTMLTableRow", "IHTMLTableRow2", "IHTMLTableRow3", "IHTMLTableRow4"],
        td: ["IHTMLTableCell", "IHTMLTableCell2", "IHTMLTableCell3"], th: ["IHTMLTableCell", "IHTMLTableCell2", "IHTMLTableCell3"],
        textarea: ["IHTMLTextAreaElement", "IHTMLTextAreaElement2", "IHTMLTextContainer"],
        title: ["IHTMLTitleElement"],
        base: ["IHTMLBaseElement", "IHTMLBaseElement2"], basefont: ["IHTMLBaseFontElement"],
    };
    const kindOf = new WeakMap();
    const tagged = (value, kind) => { if (value !== null && typeof value === "object") kindOf.set(value, kind); return value; };
    const isCollection = o => o !== null && typeof o === "object" && typeof o.length === "number" && typeof o.item === "function";
    g.__lntInterfaces = o => {
        if (o === g)
            return "#window";
        if (o === g.document)
            return "#document";
        if (o === null || typeof o !== "object")
            return "";
        const kind = kindOf.get(o);
        if (kind)
            return kind;
        if (o === g.location)
            return "IHTMLLocation";
        if (o === g.navigator)
            return "IOmNavigator";
        if (o === g.history)
            return "IOmHistory";
        if (o === g.screen)
            return "IHTMLScreen,IHTMLScreen2,IHTMLScreen3,IHTMLScreen4";
        if (o === g.localStorage || o === g.sessionStorage)
            return "IHTMLStorage,IHTMLStorage2";
        if (o === g.performance)
            return "IHTMLPerformance";
        if (g.performance && o === g.performance.timing)
            return "IHTMLPerformanceTiming";
        if (g.performance && o === g.performance.navigation)
            return "IHTMLPerformanceNavigation";
        switch (o.nodeType) {
            case 1: {
                const tag = String(o.localName || "").toLowerCase();
                return ELEMENT.concat(TAGS[tag] || ["IHTMLGenericElement"]).join(",");
            }
            case 2:
                return "IHTMLDOMAttribute,IHTMLDOMAttribute2,IHTMLDOMAttribute3," + NODE.join(",");
            case 3:
            case 4:
                return "IHTMLDOMTextNode,IHTMLDOMTextNode2,IHTMLDOMTextNode3," + NODE.join(",");
            case 7:
                return "IDOMProcessingInstruction," + NODE.join(",");
            case 8:
                return ["IHTMLCommentElement", "IHTMLCommentElement2", "IHTMLCommentElement3"].concat(ELEMENT).join(",");
            case 9:
            case 11:
                return "IHTMLDocument,IHTMLDocument2,IHTMLDocument3,IHTMLDocument4,IHTMLDocument5,IHTMLDocument6,IHTMLDocument7,IDocumentSelector," + NODE.join(",");
            case 10:
                return "IDOMDocumentType," + NODE.join(",");
        }
        if (g.Event && o instanceof g.Event)
            return "IHTMLEventObj,IHTMLEventObj2,IHTMLEventObj3,IHTMLEventObj4,IHTMLEventObj5,IHTMLEventObj6,IDOMEvent,IDOMUIEvent,IDOMMouseEvent,IDOMKeyboardEvent,IDOMCustomEvent";
        if (typeof o.getPropertyValue === "function" || typeof o.setProperty === "function")
            return "IHTMLStyle,IHTMLStyle2,IHTMLStyle3,IHTMLStyle4,IHTMLStyle5,IHTMLStyle6,IHTMLCSSStyleDeclaration,IHTMLCSSStyleDeclaration2";
        if (g.Range && o instanceof g.Range)
            return "IHTMLDOMRange";
        if (typeof o.getNamedItem === "function")
            return "IHTMLAttributeCollection,IHTMLAttributeCollection2,IHTMLAttributeCollection3,IHTMLAttributeCollection4";
        if (isCollection(o))
            return (g.NodeList && o instanceof g.NodeList) ? "IHTMLDOMChildrenCollection,IHTMLDOMChildrenCollection2"
                                                           : "IHTMLElementCollection,IHTMLElementCollection2,IHTMLElementCollection3,IHTMLElementCollection4";
        if ("top" in o && "left" in o && "right" in o && "bottom" in o)
            return "IHTMLRect,IHTMLRect2";
        return "";
    };

    const handlers = new WeakMap();
    const hostFunction = value => {
        const id = hostIds.get(plain(value));
        if (id === undefined)
            return value;
        let fn = hostHandlers.get(id);
        if (!fn) {
            fn = function (...args) { return N.external(OP.call, id, "", ...args.map(plain)); };
            hostHandlers.set(id, fn);
            handlers.set(fn, value);
        }
        return fn;
    };
    const hostHandlers = new Map();
    const fromHost = value => (typeof value === "function" && handlers.has(value)) ? handlers.get(value) : value;
    const all = node => tagged(node.querySelectorAll("*"), "IHTMLElementCollection,IHTMLElementCollection2,IHTMLElementCollection3,IHTMLElementCollection4");
    const elements = list => tagged(list, "IHTMLElementCollection,IHTMLElementCollection2,IHTMLElementCollection3,IHTMLElementCollection4");
    const children = list => tagged(list, "IHTMLDOMChildrenCollection,IHTMLDOMChildrenCollection2");
    const doc = () => g.document;
    const byTag = (root, name) => elements(root.querySelectorAll(String(name) === "*" ? "*" : String(name)));
    const value = (getter, setter) => function (kind, args) {
        if (kind === 1)
            return getter.call(this);
        if ((kind === 2 || kind === 3) && setter) {
            setter.call(this, args[0]);
            return undefined;
        }
        return missing();
    };
    const method = fn => function (kind, args) { return kind === 0 ? fn.apply(this, args) : missing(); };
    const constant = c => value(() => c, () => {});
    const insertAt = (node, where, item) => {
        switch (String(where).toLowerCase()) {
            case "beforebegin": node.parentNode && node.parentNode.insertBefore(item, node); break;
            case "afterbegin": node.insertBefore(item, node.firstChild); break;
            case "beforeend": node.appendChild(item); break;
            case "afterend": node.parentNode && node.parentNode.insertBefore(item, node.nextSibling); break;
            default: throw new Error("invalid position");
        }
        return item;
    };
    const fireIE = function (type, event) {
        return !dispatchIE(this, ieEvent(eventName(type), {}));
    };
    const storedProp = name => value(function () { return fromHost(this[name] === undefined ? null : this[name]); },
                                     function (v) { this[name] = hostFunction(v); });
    const handlerProp = name => function (kind, args) {
        if (!isEventNode(this))
            return storedProp(name).call(this, kind, args);
        const type = name.slice(2);
        if (kind === 1)
            return fromHost(getHandler(this, type));
        if (kind === 2 || kind === 3) {
            if (!args.length && quirks())
                return missing();
            setHandler(this, type, args.length ? hostFunction(args[0]) : null);
            return undefined;
        }
        return missing();
    };
    const propertyChanged = (el, name) => {
        try { dispatchIE(el, ieEvent("propertychange", { propertyName: name })); }
        catch (e) { N.report("propertychange: " + e); }
    };
    const shownText = node => [...node.childNodes].map(n => n.nodeType === 3 ? n.data
        : n.nodeType === 1 && !/^(script|style)$/i.test(n.localName) ? shownText(n) : "").join("");
    g.__lntText = () => g.document && g.document.body ? shownText(g.document.body) : "";
    const attribute = name => value(function () { return this.hasAttribute(name) ? this.getAttribute(name) : null; }, function (v) { this.setAttribute(name, String(v)); });
    let loadInfo = {};
    let windowState = { opener: null, status: "", defaultStatus: "" };
    const goPart = (part, v) => {
        const next = new URL(pageUrl.href);
        next[part] = String(v);
        go(next.href);
    };
    const cookieText = () => {
        const text = N.cookie(pageUrl.href);
        return text === null || text === undefined ? "" : String(text);
    };
    const setCookie = v => { N.cookie(pageUrl.href, String(v)); };
    const docStates = new WeakMap();
    const docState = d => {
        if (!docStates.has(d))
            docStates.set(d, { designMode: loadInfo.designMode && d === doc() ? "On" : "Inherit", expando: true, charset: "utf-8",
                               defaultCharset: "windows-1252", domain: null, enableDownload: true, baseUrl: "",
                               inheritStyleSheets: true, selection: null, selectionObject: null, typing: {} });
        return docStates.get(d);
    };
    g.__lntExpando = () => !g.document || docState(g.document).expando;
    const putDomain = function (v) {
        const host = String(g.location.hostname).toLowerCase(), want = String(v).toLowerCase();
        if (!want.includes(".") || want.startsWith(".") || !(host === want || host.endsWith("." + want)))
            failWith(0x80070057);
        docState(this).domain = String(v);
    };
    const markupContainers = new WeakSet();
    const markupContainer = () => {
        const container = doc().createDocumentFragment();
        markupContainers.add(container);
        return tagged(container, "IHTMLDocument,IHTMLDocument2,IHTMLDocument3,IHTMLDocument4,IHTMLDocument5,IHTMLDocument6," +
                                 "IHTMLDocument7,IDocumentSelector");
    };
    const parseMarkup = html => {
        const container = markupContainer(), root = doc().createElement("html");
        root.innerHTML = "<head><title></title></head><body></body>";
        container.appendChild(root);
        root.querySelector("body").innerHTML = String(html);
        return container;
    };
    const memberOf = (o, name) => {
        if (!(name in Object(o)))
            missing();
        return o[name];
    };
    const pad2 = n => String(n).padStart(2, "0");
    const stamp = (date, utc, withTime) => {
        const parts = (utc ? ["getUTCFullYear", "getUTCMonth", "getUTCDate", "getUTCHours", "getUTCMinutes", "getUTCSeconds"]
                           : ["getFullYear", "getMonth", "getDate", "getHours", "getMinutes", "getSeconds"]).map(name => date[name]());
        return pad2(parts[1] + 1) + "/" + pad2(parts[2]) + "/" + parts[0] +
               (withTime ? " " + pad2(parts[3]) + ":" + pad2(parts[4]) + ":" + pad2(parts[5]) : "");
    };
    const fileInfo = () => /^file:/i.test(pageUrl.href) ? N.fileInfo(pageUrl.href) : null;
    const headerModified = () => {
        const time = loadInfo.lastModified ? Date.parse(loadInfo.lastModified) : NaN;
        return time === time ? new Date(time) : null;
    };
    const lastModified = () => {
        const file = fileInfo(), header = headerModified();
        return file ? stamp(new Date(file[2]), true, true) : stamp(header || new Date(), false, true);
    };
    const fileModifiedDate = () => {
        const file = fileInfo(), header = headerModified();
        return file ? stamp(new Date(file[2]), true, false) : header ? stamp(header, false, false) : "";
    };
    const fileCreatedDate = () => {
        const file = fileInfo();
        return file ? stamp(new Date(file[1]), true, false) : "";
    };
    const fileUpdatedDate = () => {
        const time = N.cacheDate(pageUrl.href);
        return time === null ? "" : stamp(new Date(time), true, false);
    };
    const fileSize = () => {
        const file = fileInfo();
        return file ? String(file[0]) : loadInfo.fileSize >= 0 ? String(loadInfo.fileSize) : "";
    };

    const boxOf = el => {
        const id = el && el.nodeType === 1 ? lntIds.get(el) : undefined;
        return id === undefined ? null : N.box(id);
    };
    const offsetParentOf = (el, box) => {
        if (!box || box[7] || /^(body|html)$/.test(el.localName))
            return null;
        for (let parent = el.parentElement; parent; parent = parent.parentElement) {
            if (parent.localName === "body")
                return parent;
            const parentBox = boxOf(parent);
            if ((parentBox && parentBox[6]) || (!box[6] && /^(td|th|table)$/.test(parent.localName)))
                return parent;
        }
        return null;
    };
    const layoutOf = el => {
        N.measure();
        const box = boxOf(el);
        if (!box)
            return { parent: null, left: 0, top: 0, width: 0, height: 0 };
        const parent = offsetParentOf(el, box), parentBox = parent && boxOf(parent);
        let left = box[0], top = box[1];
        if (parentBox && !(parent.localName === "body" && !parentBox[6])) {
            left -= parentBox[0] + parentBox[4];
            top -= parentBox[1] + parentBox[5];
        }
        return { parent, left: Math.round(left), top: Math.round(top), width: Math.round(box[2]), height: Math.round(box[3]) };
    };
    const scrollToElement = (el, alignTop) => {
        const scroll = N.measure(), box = boxOf(el);
        if (!box)
            return;
        N.scroll(scroll[0], alignTop === false ? Math.max(0, Math.round(box[1] + box[3] - g.innerHeight)) : Math.round(box[1]));
    };
    const paintOrder = rows => {
        const boxed = new Map(), order = [];
        let seq = 0;
        for (const row of rows) {
            const el = find(row[0]);
            if (el)
                boxed.set(el, row);
        }
        const flow = () => ({ blocks: [], floats: [], inlines: [] });
        const collect = (el, into, context) => {
            for (const child of el.children) {
                const row = boxed.get(child);
                if (row && row[6]) {
                    if (row[7] === null) {
                        const unit = flow();
                        context.zero.push({ el: child, unit });
                        collect(child, unit, context);
                    } else {
                        const list = row[7] < 0 ? context.negative : row[7] > 0 ? context.positive : context.zero;
                        list.push({ el: child, z: row[7], at: seq++ });
                    }
                } else if (row && (row[8] === 1 || row[8] === 3)) {
                    const unit = flow();
                    (row[8] === 1 ? into.floats : into.inlines).push({ el: child, unit });
                    collect(child, unit, context);
                } else {
                    if (row)
                        (row[8] === 2 ? into.inlines : into.blocks).push({ el: child });
                    collect(child, into, context);
                }
            }
        };
        const paintFlow = unit => {
            for (const item of [...unit.blocks, ...unit.floats, ...unit.inlines]) {
                order.push(item.el);
                if (item.unit)
                    paintFlow(item.unit);
            }
        };
        const byZ = (a, b) => a.z - b.z || a.at - b.at;
        const paintContext = el => {
            const context = Object.assign(flow(), { negative: [], zero: [], positive: [] });
            collect(el, context, context);
            if (boxed.has(el))
                order.push(el);
            for (const item of context.negative.sort(byZ))
                paintContext(item.el);
            paintFlow(context);
            for (const item of context.zero) {
                if (item.unit) {
                    order.push(item.el);
                    paintFlow(item.unit);
                } else {
                    paintContext(item.el);
                }
            }
            for (const item of context.positive.sort(byZ))
                paintContext(item.el);
        };
        if (doc() && doc().documentElement)
            paintContext(doc().documentElement);
        return order.map(el => [el, boxed.get(el)]);
    };
    const elementAt = (x, y) => {
        const scroll = N.measure();
        let hit = null;
        for (const [el, [, left, top, width, height, fixed]] of paintOrder(N.boxes())) {
            const px = fixed ? x : x + scroll[0], py = fixed ? y : y + scroll[1];
            if (px >= left && py >= top && px < left + width && py < top + height)
                hit = el;
        }
        return hit;
    };
    const isTextEdit = el => /^(body|button|textarea)$/.test(el.localName) || (el.localName === "input" &&
        /^(button|hidden|password|reset|submit|text)$/.test(String(el.getAttribute("type") || "text").toLowerCase()));
    const parentTextEdit = el => {
        for (let parent = el.parentElement; parent; parent = parent.parentElement)
            if (isTextEdit(parent))
                return parent;
        return null;
    };

    const frameList = () => g.document ? [...g.document.querySelectorAll("iframe,frame")] : [];
    const frameWindows = new WeakMap();
    const frameWindow = el => {
        if (!frameWindows.has(el)) {
            if (!lntIds.has(el))
                lntIds.set(el, String(nextId++));
            const src = el.getAttribute("src");
            /* FIXME: a frame keeps its first document; later src changes and removal of the element are not followed */
            const handle = N.frame(lntIds.get(el), (src && resolve(src)) || "about:blank");
            const child = handle === null ? null : g.__lntHost(handle);
            /* FIXME: the child window's parent, top and frameElement are the child itself, not this window and element */
            if (child && el.hasAttribute("name"))
                child.name = el.getAttribute("name");
            frameWindows.set(el, child);
        }
        return frameWindows.get(el);
    };
    const frameItem = index => {
        const list = frameList();
        const el = typeof index === "number" ? list[index]
                 : list.find(f => f.getAttribute("name") === String(index)) || list.find(f => f.id === String(index));
        if (!el)
            throw new Error("no frame " + index);
        return frameWindow(el);
    };
    /* FIXME: only strings, numbers, booleans and null cross between documents; other values arrive as undefined */
    const crossable = v => v === null || typeof v === "string" || typeof v === "number" || typeof v === "boolean" ? v : undefined;
    const DIALOG_UNITS = { px: 1, cm: 96 / 2.54, mm: 96 / 25.4, in: 96, pt: 96 / 72, pc: 16 };
    const dialogLength = text => {
        /* FIXME: em and ex lengths are ignored */
        const match = /^\s*(-?\d*\.?\d+)\s*(px|cm|mm|in|pt|pc)?\s*$/i.exec(text);
        return match ? +match[1] * DIALOG_UNITS[(match[2] || "px").toLowerCase()] : NaN;
    };
    const showModalDialog = (url, args, options) => {
        const features = {};
        for (const part of String(options ?? "").split(";")) {
            const at = part.indexOf(":");
            if (at > 0)
                features[part.slice(0, at).trim().toLowerCase()] = part.slice(at + 1).trim();
        }
        const length = name => features[name] === undefined ? NaN : dialogLength(features[name]);
        const center = features.center === undefined || !/^(no|0|off)$/i.test(features.center);
        const target = resolve(String(url));
        if (!target)
            throw new Error("invalid dialog url " + url);
        const value = typeof args === "string" ? args.slice(0, 4096) : crossable(args);
        return N.modalDialog(target, value, length("dialogwidth"), length("dialogheight"), length("dialogleft"),
                             length("dialogtop"), center ? 1 : 0);
    };
    g.__lntDialogResult = () => crossable(g.returnValue);

    const BLOCKS = "p,div,h1,h2,h3,h4,h5,h6,li,td,th,blockquote,pre,address,center,dd,dt";
    const INLINE = { bold: ["b", "b,strong"], italic: ["i", "i,em"], underline: ["u", "u"], strikethrough: ["strike", "strike,s"],
                     subscript: ["sub", "sub"], superscript: ["sup", "sup"] };
    const FONT = { fontname: "face", fontsize: "size", forecolor: "color" };
    const JUSTIFY = { justifyleft: "left", justifycenter: "center", justifyright: "right", justifyfull: "justify", justifynone: "" };
    const LISTS = { insertorderedlist: "ol", insertunorderedlist: "ul" };
    const CLIPBOARD = new Set(["copy", "cut", "paste"]);
    const COMMANDS = new Set([...Object.keys(INLINE), ...Object.keys(FONT), ...Object.keys(JUSTIFY), ...Object.keys(LISTS),
                              ...CLIPBOARD, "backcolor", "createlink", "unlink", "indent", "outdent", "inserthorizontalrule",
                              "delete", "removeformat", "selectall", "unselect"]);
    const commandKey = name => {
        const key = String(name).toLowerCase();
        if (!COMMANDS.has(key))
            throw new Error("unsupported command " + name);
        return key;
    };
    const editing = d => docState(d).designMode === "On";
    const currentSelection = d => {
        const state = docState(d), s = state.selection;
        if (s && (!d.documentElement || !d.documentElement.contains(s.root)))
            state.selection = null;
        if (state.selection) {
            s.end = Math.min(s.end, s.root.childNodes.length);
            s.start = Math.min(s.start, s.end);
        } else if (editing(d) && d.body) {
            state.selection = { root: d.body, start: 0, end: 0 };
        }
        return state.selection;
    };
    const collapsed = s => !!s && s.start === s.end;
    const caretBlock = (s, create) => {
        if (s.root.nodeType === 1 && s.root !== doc().body && s.root.matches(BLOCKS))
            return s.root;
        const block = within(s.root.childNodes[s.start] || s.root, BLOCKS);
        if (block || !create)
            return block;
        const paragraph = doc().createElement("p");
        s.root.insertBefore(paragraph, s.root.childNodes[s.start] || null);
        s.root = paragraph;
        s.start = s.end = 0;
        return paragraph;
    };
    const selectedNodes = s => s ? [...s.root.childNodes].slice(s.start, s.end) : [];
    const selectedTexts = s => {
        const texts = [];
        const walk = node => {
            if (node.nodeType === 3) {
                if (node.data.length)
                    texts.push(node);
            } else if (node.nodeType === 1 && !/^(script|style)$/.test(node.localName)) {
                for (const child of [...node.childNodes])
                    walk(child);
            }
        };
        selectedNodes(s).forEach(walk);
        return texts;
    };
    const within = (node, selector) => {
        const stop = doc().body;
        for (let parent = node.parentNode; parent && parent !== stop && parent.nodeType === 1; parent = parent.parentNode)
            if (parent.matches(selector))
                return parent;
        return null;
    };
    const unwrap = el => {
        const parent = el.parentNode;
        while (el.firstChild)
            parent.insertBefore(el.firstChild, el);
        el.remove();
    };
    const wrapNode = (node, tag, attributes) => {
        const wrapper = doc().createElement(tag);
        for (const [name, v] of Object.entries(attributes || {}))
            wrapper.setAttribute(name, v);
        node.parentNode.insertBefore(wrapper, node);
        wrapper.appendChild(node);
        return wrapper;
    };
    const edit = (s, change) => {
        const before = s.root.childNodes.length;
        change();
        s.end = Math.max(s.start, Math.min(s.root.childNodes.length, s.end + s.root.childNodes.length - before));
    };
    const inlineState = (s, selector) => {
        const texts = selectedTexts(s), on = texts.filter(t => within(t, selector)).length;
        return { all: texts.length > 0 && on === texts.length, some: on > 0 && on < texts.length };
    };
    const blocksOf = s => {
        const blocks = [];
        for (const text of selectedTexts(s)) {
            const block = within(text, BLOCKS) || wrapNode(text, "div");
            if (!blocks.includes(block))
                blocks.push(block);
        }
        return blocks;
    };
    const LEGACY_FONT_SCALES = [3 / 4, 8 / 9, 1, 6 / 5, 3 / 2, 2, 3];
    const legacyFontSize = (pixels, medium) => {
        for (let size = 1; size < 7; size++)
            if (pixels < medium * (LEGACY_FONT_SCALES[size - 1] + LEGACY_FONT_SCALES[size]) / 2)
                return size;
        return 7;
    };
    const fontValue = (s, attribute) => {
        const text = selectedTexts(s)[0], font = text && within(text, "font[" + attribute + "]");
        if (font)
            return attribute === "size" ? parseInt(font.getAttribute(attribute), 10) || 0 : font.getAttribute(attribute);
        if (!text)
            return attribute === "size" ? 0 : "";
        const measured = N.measure();
        for (let el = text.parentElement; el; el = el.parentElement) {
            const box = boxOf(el);
            if (box)
                return attribute === "face" ? box[8] : attribute === "size" ? legacyFontSize(box[9], measured[2]) : box[10];
        }
        return attribute === "size" ? 0 : "";
    };
    const removeSelected = s => {
        for (const node of selectedNodes(s))
            node.remove();
        s.end = s.start;
    };
    const makeList = (s, tag) => {
        const nodes = selectedNodes(s);
        if (nodes.length === 1 && nodes[0].nodeType === 1 && nodes[0].localName === tag) {
            const list = nodes[0];
            for (const item of [...list.children]) {
                const paragraph = doc().createElement("p");
                while (item.firstChild)
                    paragraph.appendChild(item.firstChild);
                list.parentNode.insertBefore(paragraph, list);
            }
            list.remove();
            return;
        }
        if (!nodes.length)
            return;
        const list = doc().createElement(tag);
        s.root.insertBefore(list, nodes[0]);
        for (const node of nodes) {
            const item = doc().createElement("li");
            if (node.nodeType === 1 && node.matches(BLOCKS)) {
                while (node.firstChild)
                    item.appendChild(node.firstChild);
                node.remove();
            } else {
                item.appendChild(node);
            }
            list.appendChild(item);
        }
    };
    const runCommand = (s, key, v) => {
        if (INLINE[key]) {
            const [tag, selector] = INLINE[key], texts = selectedTexts(s);
            if (inlineState(s, selector).all) {
                /* FIXME: removes the whole formatting element, not only its selected part */
                for (const text of texts)
                    for (let el; (el = within(text, selector)); )
                        unwrap(el);
            } else {
                for (const text of texts)
                    if (!within(text, selector))
                        wrapNode(text, tag);
            }
        } else if (FONT[key]) {
            for (const text of selectedTexts(s)) {
                if (text.parentNode.localName === "font" && text.parentNode.childNodes.length === 1)
                    text.parentNode.setAttribute(FONT[key], String(v));
                else
                    wrapNode(text, "font", { [FONT[key]]: String(v) });
            }
        } else if (key === "backcolor") {
            for (const text of selectedTexts(s))
                wrapNode(text, "span", { style: "background-color: " + String(v) });
        } else if (key in JUSTIFY) {
            for (const block of blocksOf(s)) {
                if (JUSTIFY[key])
                    block.setAttribute("align", JUSTIFY[key]);
                else
                    block.removeAttribute("align");
            }
        } else if (key === "createlink") {
            for (const text of selectedTexts(s)) {
                const link = within(text, "a");
                if (link)
                    link.setAttribute("href", String(v));
                else
                    wrapNode(text, "a", { href: String(v) });
            }
        } else if (key === "unlink") {
            for (const text of selectedTexts(s))
                for (let link; (link = within(text, "a[href]")); )
                    unwrap(link);
        } else if (key === "removeformat") {
            for (const text of selectedTexts(s))
                for (let el; (el = within(text, "b,strong,i,em,u,strike,s,sub,sup,font,span")); )
                    unwrap(el);
        } else if (LISTS[key]) {
            makeList(s, LISTS[key]);
        } else if (key === "indent") {
            const nodes = selectedNodes(s);
            if (nodes.length) {
                const quote = doc().createElement("blockquote");
                s.root.insertBefore(quote, nodes[0]);
                for (const node of nodes)
                    quote.appendChild(node);
            }
        } else if (key === "outdent") {
            const quotes = selectedNodes(s).filter(node => node.nodeType === 1 && node.localName === "blockquote");
            const texts = selectedTexts(s), outer = texts.length ? within(texts[0], "blockquote") : null;
            for (const quote of quotes.length ? quotes : outer ? [outer] : [])
                unwrap(quote);
        } else if (key === "delete" || key === "cut") {
            removeSelected(s);
        } else if (key === "inserthorizontalrule") {
            removeSelected(s);
            s.root.insertBefore(doc().createElement("hr"), s.root.childNodes[s.start] || null);
            s.start = s.end = s.start + 1;
        } else if (key === "paste") {
            removeSelected(s);
            s.root.insertBefore(doc().createTextNode(String(v)), s.root.childNodes[s.start] || null);
            s.start = s.end = s.start + 1;
        }
    };
    const copySelection = (d, s) => {
        if (!s || s.end <= s.start)
            return false;
        const range = textRange(d, s);
        return N.clipboard(range.text, range.htmlText) === true;
    };
    const commandState = (d, name) => {
        const key = commandKey(name), s = currentSelection(d);
        if (INLINE[key])
            return inlineState(s, INLINE[key][1]).all;
        if (key in JUSTIFY) {
            const blocks = collapsed(s) ? [caretBlock(s, false)] : selectedTexts(s).map(text => within(text, BLOCKS));
            return !!JUSTIFY[key] && blocks.length > 0 &&
                   blocks.every(block => block && String(block.getAttribute("align") || "").toLowerCase() === JUSTIFY[key]);
        }
        if (LISTS[key]) {
            const texts = selectedTexts(s);
            return texts.length > 0 && texts.every(text => within(text, LISTS[key]));
        }
        return false;
    };
    const commandValue = (d, name) => {
        const key = commandKey(name), s = currentSelection(d), typed = docState(d).typing[FONT[key]];
        if (FONT[key] && collapsed(s) && typed !== undefined)
            return FONT[key] === "size" ? parseInt(typed, 10) || 0 : typed;
        if (FONT[key])
            return fontValue(s, FONT[key]);
        if (key === "backcolor") {
            const text = selectedTexts(s)[0], span = text && within(text, "span[style]");
            return span && span.style ? span.style.backgroundColor || "" : "";
        }
        return commandState(d, key);
    };
    const execCommand = (d, name, v) => {
        const key = commandKey(name), state = docState(d);
        if (key === "selectall") {
            if (!d.body)
                return false;
            state.selection = { root: d.body, start: 0, end: d.body.childNodes.length };
            state.typing = {};
            return true;
        }
        if (key === "unselect") {
            state.selection = null;
            state.typing = {};
            return true;
        }
        const s = currentSelection(d);
        if (key === "copy")
            return copySelection(d, s);
        if (!editing(d) || !s)
            return false;
        if (key === "cut" && !copySelection(d, s))
            return false;
        if (key === "paste") {
            v = N.clipboard();
            if (typeof v !== "string")
                return false;
        }
        if (collapsed(s) && FONT[key]) {
            state.typing[FONT[key]] = String(v);
            return true;
        }
        if (collapsed(s) && key in JUSTIFY) {
            const block = caretBlock(s, true);
            if (JUSTIFY[key])
                block.setAttribute("align", JUSTIFY[key]);
            else
                block.removeAttribute("align");
            return true;
        }
        edit(s, () => runCommand(s, key, v));
        return true;
    };
    const textRange = (d, s) => {
        const range = s ? { root: s.root, start: s.start, end: s.end } : null;
        const nodes = () => range && d.documentElement && d.documentElement.contains(range.root) ? selectedNodes(range) : [];
        return tagged({
            get text() { return nodes().map(node => node.nodeType === 3 ? node.data : node.nodeType === 1 ? shownText(node) : "").join(""); },
            get htmlText() { return nodes().map(node => node.nodeType === 3 ? node.data : node.nodeType === 1 ? node.outerHTML : "").join(""); },
            parentElement() { return range ? range.root : d.body; },
        }, "IHTMLTxtRange");
    };
    const selectionObject = d => {
        const state = docState(d);
        if (!state.selectionObject)
            state.selectionObject = tagged({
                get type() { const s = currentSelection(d); return s && s.end > s.start ? "Text" : "None"; },
                empty() { state.selection = null; },
                clear() { const s = currentSelection(d); if (s) edit(s, () => removeSelected(s)); },
                createRange() { return textRange(d, currentSelection(d)); },
            }, "IHTMLSelectionObject,IHTMLSelectionObject2");
        return state.selectionObject;
    };
    const compat = {
        "IHTMLElement.innerText": value(function () { return shownText(this); }, function (v) { this.textContent = v; }),
        "IHTMLElement.id": attribute("id"),
        "IHTMLElement.title": attribute("title"),
        "IHTMLElement.className": attribute("class"),
        "IHTMLElement.outerText": value(function () { return this.textContent; }, function (v) { this.replaceWith(doc().createTextNode(String(v))); }),
        "IHTMLElement.tagName": value(function () { return String(this.tagName).toUpperCase(); }),
        "IHTMLElement.parentElement": value(function () { return this.parentElement; }),
        "IHTMLElement.document": value(function () { return this.ownerDocument; }),
        "IHTMLElement.all": value(function () { return all(this); }),
        "IHTMLElement.children": value(function () { return elements(this.children); }),
        "IHTMLElement.sourceIndex": value(function () { return [...doc().querySelectorAll("*")].indexOf(this); }),
        "IHTMLElement.recordNumber": constant(null),
        "IHTMLElement.isTextEdit": value(function () { return isTextEdit(this); }),
        "IHTMLElement.parentTextEdit": value(function () { return parentTextEdit(this); }),
        "IHTMLElement.offsetLeft": value(function () { return layoutOf(this).left; }),
        "IHTMLElement.offsetTop": value(function () { return layoutOf(this).top; }),
        "IHTMLElement.offsetWidth": value(function () { return layoutOf(this).width; }),
        "IHTMLElement.offsetHeight": value(function () { return layoutOf(this).height; }),
        "IHTMLElement.offsetParent": value(function () { return layoutOf(this).parent; }),
        "IHTMLElement.scrollIntoView": method(function (alignTop) { scrollToElement(this, alignTop); }),
        "IHTMLElement.filters": value(function () { return tagged([], "IHTMLFiltersCollection"); }),
        "IHTMLElement.language": value(function () { return this.getAttribute("language") || ""; }, function (v) { this.setAttribute("language", String(v)); }),
        "IHTMLElement.getAttribute": method(function (name) { const v = this.getAttribute(String(name)); return v === null ? null : v; }),
        "IHTMLElement.setAttribute": method(function (name, v) { this.setAttribute(String(name), String(v)); }),
        "IHTMLElement.removeAttribute": method(function (name) { const had = this.hasAttribute(String(name)); this.removeAttribute(String(name)); return had; }),
        "IHTMLElement.contains": method(function (other) { return !!other && this.contains(other); }),
        "IHTMLElement.insertAdjacentHTML": method(function (where, html) {
            const t = doc().createElement("template");
            t.innerHTML = String(html);
            const nodes = [...(t.content || t).childNodes];
            const order = /^(afterbegin|afterend)$/i.test(where) ? nodes.reverse() : nodes;
            for (const n of order) insertAt(this, where, n);
        }),
        "IHTMLElement.insertAdjacentText": method(function (where, text) { insertAt(this, where, doc().createTextNode(String(text))); }),
        "IHTMLElement.toString": method(function () { return this.localName === "a" ? this.href : "[object]"; }),
        "IHTMLElement2.scopeName": constant("HTML"),
        "IHTMLElement2.tagUrn": constant(""),
        "IHTMLElement2.currentStyle": value(function () { return tagged(g.getComputedStyle(this), "IHTMLCurrentStyle,IHTMLCurrentStyle2,IHTMLCurrentStyle3,IHTMLCurrentStyle4"); }),
        "IHTMLElement2.runtimeStyle": value(function () { return this.style; }),
        "IHTMLElement2.readyState": constant("complete"),
        "IHTMLElement2.canHaveChildren": constant(true),
        "IHTMLElement2.setCapture": method(() => {}),
        "IHTMLElement2.releaseCapture": method(() => {}),
        "IHTMLElement2.componentFromPoint": method(() => ""),
        "IHTMLElement2.doScroll": method(() => { if (!inPlaceActive) failWith(0x8000000A); }),
        "IHTMLElement2.getElementsByTagName": method(function (name) { return byTag(this, name); }),
        "IHTMLElement2.attachEvent": method(function (type, fn) { return this.attachEvent(type, hostFunction(fn)); }),
        "IHTMLElement2.detachEvent": method(function (type, fn) { return this.detachEvent(type, hostFunction(fn)); }),
        "IHTMLElement2.addFilter": method(() => {}),
        "IHTMLElement2.removeFilter": method(() => {}),
        "IHTMLElement2.behaviorUrns": value(function () { return tagged([], "IHTMLElementCollection"); }),
        "IHTMLElement2.addBehavior": method(() => 0),
        "IHTMLElement2.removeBehavior": method(() => false),
        "IHTMLElement2.tabIndex": value(function () { return +this.getAttribute("tabindex") || 0; }, function (v) { this.setAttribute("tabindex", String(v)); }),
        "IHTMLElement2.accessKey": value(function () { return this.getAttribute("accesskey") || ""; }, function (v) { this.setAttribute("accesskey", String(v)); }),
        "IHTMLElement2.dir": value(function () { return this.getAttribute("dir") || ""; }, function (v) { this.setAttribute("dir", String(v)); }),
        "IHTMLElement2.getExpression": method(() => null),
        "IHTMLElement2.setExpression": method(() => {}),
        "IHTMLElement2.removeExpression": method(() => false),
        "IHTMLElement2.readyStateValue": constant(4),
        "IHTMLElement3.isContentEditable": value(function () { return this.getAttribute("contenteditable") === "true"; }),
        "IHTMLElement3.contentEditable": value(function () { return this.getAttribute("contenteditable") || "inherit"; }, function (v) { this.setAttribute("contenteditable", String(v)); }),
        "IHTMLElement3.disabled": value(function () { return this.hasAttribute("disabled"); }, function (v) { v ? this.setAttribute("disabled", "") : this.removeAttribute("disabled"); }),
        "IHTMLElement3.isDisabled": value(function () { return this.hasAttribute("disabled"); }),
        "IHTMLElement3.hideFocus": value(function () { return false; }, () => {}),
        "IHTMLElement3.inflateBlock": value(function () { return false; }, () => {}),
        "IHTMLElement3.glyphMode": constant(0),
        "IHTMLElement3.isMultiLine": constant(true),
        "IHTMLElement3.canHaveHTML": constant(true),
        "IHTMLElement3.mergeAttributes": method(function (source) { for (const a of [...source.attributes]) this.setAttribute(a.name, a.value); }),
        "IHTMLElement3.fireEvent": method(function (type, event) { return fireIE.call(this, type, event); }),
        "IHTMLElement3.dragDrop": method(() => false),
        "IHTMLElement3.setActive": method(() => {}),
        "IHTMLElement4.normalize": method(function () { this.normalize && this.normalize(); }),
        "IHTMLElement6.msMatchesSelector": method(function (s) { return this.matches(String(s)); }),
        "IHTMLElement6.ie9_tagName": value(function () { return String(this.tagName).toUpperCase(); }),
        "IHTMLElement6.ie9_nodeName": value(function () { return this.nodeName; }),
        "IHTMLElement6.getElementsByTagNameNS": method(function (ns, name) { return byTag(this, name); }),
        "IHTMLElement6.getElementsByClassName": method(function (name) { return elements(this.getElementsByClassName(String(name))); }),
        "IHTMLElement6.hasAttributes": method(function () { return this.attributes.length > 0; }),
        "IHTMLUniqueName.uniqueID": value(function () { if (!this.__lntUnique) this.__lntUnique = "ms__id" + (++uniqueSeed); return this.__lntUnique; }),
        "IHTMLUniqueName.uniqueNumber": value(function () { if (!this.__lntUniqueNumber) this.__lntUniqueNumber = ++uniqueSeed; return this.__lntUniqueNumber; }),
        "IHTMLDOMNode.childNodes": value(function () { return children(this.childNodes); }),
        "IHTMLDOMNode.attributes": value(function () { return this.attributes ? tagged(this.attributes, "IHTMLAttributeCollection,IHTMLAttributeCollection2,IHTMLAttributeCollection3,IHTMLAttributeCollection4") : null; }),
        "IHTMLDOMNode.insertBefore": method(function (node, ref) { return this.insertBefore(node, ref === undefined ? null : ref); }),
        "IHTMLDOMNode.removeNode": method(function () { if (this.parentNode) this.parentNode.removeChild(this); return this; }),
        "IHTMLDOMNode.swapNode": method(function (other) {
            const a = doc().createTextNode(""), b = doc().createTextNode("");
            this.replaceWith(a); other.replaceWith(b); a.replaceWith(other); b.replaceWith(this); return this;
        }),
        "IHTMLDOMNode.replaceNode": method(function (other) { this.replaceWith(other); return this; }),
        "IHTMLDOMNode.nodeValue": value(function () { return this.nodeValue; }, function (v) { this.nodeValue = v === null ? null : String(v); }),
        "IHTMLDOMNode2.ownerDocument": value(function () { return this.ownerDocument; }),
        "IHTMLDOMNode3.isSupported": method(() => true),
        "IHTMLDOMNode3.ie9_appendChild": method(function (n) { return this.appendChild(n); }),
        "IHTMLDOMNode3.ie9_insertBefore": method(function (n, ref) { return this.insertBefore(n, ref === undefined ? null : ref); }),
        "IHTMLDOMNode3.ie9_removeChild": method(function (n) { return this.removeChild(n); }),
        "IHTMLDOMNode3.ie9_replaceChild": method(function (n, o) { return this.replaceChild(n, o); }),
        "IHTMLDOMNode3.ie9_cloneNode": method(function (deep) { return this.cloneNode(!!deep); }),
        "IHTMLDOMNode3.ie9_hasAttributes": method(function () { return !!this.attributes && this.attributes.length > 0; }),
        "IHTMLDOMNode3.ie9_nodeValue": value(function () { return this.nodeValue; }, function (v) { this.nodeValue = v; }),
        "IHTMLDOMTextNode.data": value(function () { return this.data; }, function (v) { this.data = String(v); }),
        "IHTMLDOMTextNode.length": value(function () { return this.data.length; }),
        "IHTMLDOMTextNode.toString": method(function () { return "[object Text]"; }),
        "IHTMLDOMTextNode.splitText": method(function (at) { return this.splitText(at); }),
        "IHTMLElementCollection.toString": method(function () { return "[object HTMLCollection]"; }),
        "IHTMLElementCollection.length": value(function () { return this.length; }),
        "IHTMLElementCollection.item": method(function (name, index) {
            const list = [...this];
            if (typeof name === "number")
                return list[name] === undefined ? null : list[name];
            if (name === undefined || name === null)
                return elements(list);
            const found = list.filter(e => e.id === String(name) || (e.getAttribute && e.getAttribute("name") === String(name)));
            if (typeof index === "number")
                return found[index] === undefined ? null : found[index];
            return found.length === 0 ? null : found.length === 1 ? found[0] : elements(found);
        }),
        "IHTMLElementCollection.tags": method(function (name) { return elements([...this].filter(e => String(e.localName).toLowerCase() === String(name).toLowerCase())); }),
        "IHTMLElementCollection._newEnum": value(function () { return tagged([...this], "#enum"); }),
        "IHTMLDOMChildrenCollection.item": method(function (index) { const n = this[index]; if (n === undefined) throw new Error("invalid arg"); return n; }),
        "IHTMLDOMChildrenCollection._newEnum": value(function () { return tagged([...this], "#enum"); }),
        "IHTMLAttributeCollection.item": method(function (name) { return typeof name === "number" ? this[name] : this.getNamedItem(String(name)); }),
        "IHTMLAttributeCollection._newEnum": value(function () { return tagged([...this], "#enum"); }),
        "IHTMLDOMAttribute.nodeName": value(function () { return this.name; }),
        "IHTMLDOMAttribute.nodeValue": value(function () { return this.value; }, function (v) { this.value = String(v); }),
        "IHTMLDOMAttribute.specified": constant(true),
        "IHTMLDOMAttribute2.expando": constant(false),
        "IHTMLDocument2.all": value(function () { return all(this); }),
        "IHTMLDocument2.images": value(function () { return elements(this.querySelectorAll("img")); }),
        "IHTMLDocument2.applets": value(function () { return elements(this.querySelectorAll("applet,object")); }),
        "IHTMLDocument2.links": value(function () { return elements(this.querySelectorAll("a[href],area[href]")); }),
        "IHTMLDocument2.forms": value(function () { return elements(this.querySelectorAll("form")); }),
        "IHTMLDocument2.anchors": value(function () { return elements(this.querySelectorAll("a[name], a[id]")); }),
        "IHTMLDocument2.scripts": value(function () { return elements(this.querySelectorAll("script")); }),
        "IHTMLDocument2.embeds": value(function () { return elements(this.querySelectorAll("embed")); }),
        "IHTMLDocument2.plugins": value(function () { return elements(this.querySelectorAll("embed")); }),
        "IHTMLDocument2.frames": value(() => g),
        "IHTMLDocument2.activeElement": value(function () { return this.activeElement || this.body; }),
        "IHTMLDocument2.designMode": value(function () { return docState(this).designMode; }, function (v) {
            const mode = { on: "On", off: "Off", inherit: "Inherit" }[String(v).toLowerCase()];
            if (!mode)
                throw new Error("invalid designMode " + v);
            if (mode === "On" && this === doc() && docState(this).designMode !== "On")
                N.state("designmode");
            docState(this).designMode = mode;
        }),
        "IHTMLDocument2.selection": value(function () { return selectionObject(this); }),
        "IHTMLDocument2.alinkColor": value(function () { return this.body ? this.body.getAttribute("alink") || "" : ""; }, function (v) { this.body && this.body.setAttribute("alink", String(v)); }),
        "IHTMLDocument2.bgColor": value(function () { return this.body ? this.body.getAttribute("bgcolor") || "#ffffff" : "#ffffff"; }, function (v) { this.body && this.body.setAttribute("bgcolor", String(v)); }),
        "IHTMLDocument2.fgColor": value(function () { return this.body ? this.body.getAttribute("text") || "#000000" : "#000000"; }, function (v) { this.body && this.body.setAttribute("text", String(v)); }),
        "IHTMLDocument2.linkColor": value(function () { return this.body ? this.body.getAttribute("link") || "#0000ff" : "#0000ff"; }, function (v) { this.body && this.body.setAttribute("link", String(v)); }),
        "IHTMLDocument2.vlinkColor": value(function () { return this.body ? this.body.getAttribute("vlink") || "#800080" : "#800080"; }, function (v) { this.body && this.body.setAttribute("vlink", String(v)); }),
        "IHTMLDocument2.referrer": value(() => String(loadInfo.referrer || "")),
        "IHTMLDocument2.lastModified": value(lastModified),
        "IHTMLDocument2.domain": value(function () { return docState(this).domain ?? g.location.hostname; }, putDomain),
        "IHTMLDocument2.cookie": value(() => N.cookie(pageUrl.href) ?? null, setCookie),
        "IHTMLDocument2.location": value(function () { return markupContainers.has(this) ? failWith(0x8000FFFF) : memberOf(this, "location"); },
                                          function (v) { memberOf(this, "location"); this.location = v; }),
        "IHTMLDocument2.body": value(function () { return markupContainers.has(this) ? this.querySelector("body") : memberOf(this, "body"); }),
        "IMarkupServices.CreateMarkupContainer": method(markupContainer),
        "IMarkupServices.ParseString": method(parseMarkup),
        "IHTMLDocument2.expando":value(function () { return docState(this).expando; }, function (v) { docState(this).expando = !!v; }),
        "IHTMLDocument2.charset": value(function () { return docState(this).charset; }, function (v) { docState(this).charset = String(v); }),
        "IHTMLDocument2.defaultCharset": value(function () { return docState(this).defaultCharset; }, function (v) { docState(this).defaultCharset = String(v); }),
        "IHTMLDocument2.mimeType": value(() => String(loadInfo.mimeName || "")),
        "IHTMLDocument2.fileSize": value(fileSize),
        "IHTMLDocument2.fileCreatedDate": value(fileCreatedDate),
        "IHTMLDocument2.fileModifiedDate": value(fileModifiedDate),
        "IHTMLDocument2.fileUpdatedDate": value(fileUpdatedDate),
        "IHTMLDocument2.security": value(() => loadInfo.security ? String(loadInfo.security)
                                                                 : "This type of document does not have a security certificate."),
        "IHTMLDocument2.protocol": value(() => g.location.protocol === "https:" ? "HyperText Transfer Protocol with Privacy" : "HyperText Transfer Protocol"),
        "IHTMLDocument2.nameProp": value(function () { return this.title; }),
        "IHTMLDocument2.write": method(function (...parts) { this.write(...parts.flat()); }),
        "IHTMLDocument2.writeln": method(function (...parts) { this.writeln(...parts.flat()); }),
        "IHTMLDocument2.open": method(function () { return this.open(); }),
        "IHTMLDocument2.close": method(function () { this.close(); }),
        "IHTMLDocument2.clear": method(() => {}),
        "IHTMLDocument2.queryCommandSupported": method(name => COMMANDS.has(String(name).toLowerCase())),
        "IHTMLDocument2.queryCommandEnabled": method(function (name) {
            const key = commandKey(name);
            return key === "selectall" || key === "unselect" || CLIPBOARD.has(key) || editing(this);
        }),
        "IHTMLDocument2.queryCommandState": method(function (name) { return commandState(this, name); }),
        "IHTMLDocument2.queryCommandIndeterm": method(function (name) {
            const key = commandKey(name);
            return !!INLINE[key] && inlineState(currentSelection(this), INLINE[key][1]).some;
        }),
        /* TODO: queryCommandText returns no command description */
        "IHTMLDocument2.queryCommandText": method(() => ""),
        "IHTMLDocument2.queryCommandValue": method(function (name) { return commandValue(this, name); }),
        "IHTMLDocument2.execCommand": method(function (name, showUI, v) { return execCommand(this, name, v); }),
        "IHTMLDocument2.execCommandShowHelp": method(() => false),
        "IHTMLDocument2.elementFromPoint": method((x, y) => elementAt(+x || 0, +y || 0)),
        "IHTMLDocument2.parentWindow": value(() => g),
        "IHTMLDocument2.styleSheets": value(function () { return tagged([...this.querySelectorAll("style,link[rel=stylesheet]")], "IHTMLStyleSheetsCollection,IHTMLStyleSheetsCollection2"); }),
        "IHTMLDocument2.toString": method(() => "[object Document]"),
        "IHTMLDocument2.createStyleSheet": method(function (url) {
            const node = url ? this.createElement("link") : this.createElement("style");
            if (url) { node.setAttribute("rel", "stylesheet"); node.setAttribute("href", String(url)); }
            (this.head || this.documentElement).appendChild(node);
            return tagged(node, "IHTMLStyleSheet,IHTMLStyleSheet2,IHTMLStyleSheet4");
        }),
        "IHTMLDocument2.createElement": method(function (tag) {
            const s = String(tag).trim();
            if (s.startsWith("<")) { const t = this.createElement("template"); t.innerHTML = s; return (t.content || t).firstChild; }
            return this.createElement(s);
        }),
        "IHTMLDocument3.releaseCapture": method(() => {}),
        "IHTMLDocument3.recalc": method(() => {}),
        "IHTMLDocument3.uniqueID": value(() => "ms__id" + (++uniqueSeed)),
        "IHTMLDocument3.attachEvent": method(function (type, fn) { return this.attachEvent(type, hostFunction(fn)); }),
        "IHTMLDocument3.detachEvent": method(function (type, fn) { return this.detachEvent(type, hostFunction(fn)); }),
        "IHTMLDocument3.dir": value(function () { return this.documentElement.getAttribute("dir") || ""; }, function (v) { this.documentElement.setAttribute("dir", String(v)); }),
        "IHTMLDocument3.parentDocument": constant(null),
        "IHTMLDocument3.enableDownload": value(function () { return docState(this).enableDownload; }, function (v) { docState(this).enableDownload = !!v; }),
        "IHTMLDocument3.baseUrl": value(function () { return docState(this).baseUrl; }, function (v) { docState(this).baseUrl = String(v); }),
        "IHTMLDocument3.childNodes": value(function () { return children(this.childNodes); }),
        "IHTMLDocument3.inheritStyleSheets": value(function () { return docState(this).inheritStyleSheets; }, function (v) { docState(this).inheritStyleSheets = !!v; }),
        "IHTMLDocument3.getElementsByName": method(function (name) { return elements(this.querySelectorAll("[name=\"" + String(name).replace(/"/g, "\\\"") + "\"]")); }),
        "IHTMLDocument3.getElementsByTagName": method(function (name) { return byTag(this, name); }),
        "IHTMLDocument4.focus": method(() => {}),
        "IHTMLDocument4.hasFocus": method(() => true),
        "IHTMLDocument4.namespaces": value(() => tagged([], "IHTMLNamespaceCollection")),
        "IHTMLDocument4.media": value(() => "", () => {}),
        "IHTMLDocument4.createEventObject": method(() => new g.Event("")),
        "IHTMLDocument4.fireEvent": method(function (type, event) { return fireIE.call(this, type, event); }),
        "IHTMLDocument4.URLUnencoded": value(() => decodeURI(g.location.href)),
        "IHTMLDocument5.compatMode": value(function () { return this.doctype ? "CSS1Compat" : "BackCompat"; }),
        "IHTMLDocument6.documentMode": value(function () { return this.doctype ? 11 : 5; }),
        "IHTMLDocument6.compatible": value(() => tagged([], "IHTMLDocumentCompatibleInfoCollection")),
        "IHTMLDocument6.updateSettings": method(() => {}),
        "IHTMLDocument7.defaultView": value(() => g),
        "IHTMLDocument7.getElementsByTagNameNS": method(function (ns, name) { return byTag(this, name); }),
        "IHTMLDocument7.getElementsByClassName": method(function (name) { return elements(this.getElementsByClassName(String(name))); }),
        "IHTMLDocument7.characterSet": constant("utf-8"),
        "IHTMLDocument7.inputEncoding": constant("utf-8"),
        "IHTMLDocument7.xmlEncoding": constant(null),
        "IHTMLDocument7.xmlStandalone": value(() => false, () => {}),
        "IHTMLDocument7.xmlVersion": value(() => null, () => {}),
        "IHTMLDocument7.hasAttributes": method(() => false),
        "IHTMLDocument7.ie9_body": value(function () { return this.body; }, () => {}),
        "IHTMLWindow2.length": value(() => frameList().length),
        "IHTMLWindow2.item": method(index => frameItem(index)),
        "IHTMLWindow2._newEnum": value(() => tagged(frameList().map(frameWindow), "#enum")),
        "IHTMLWindow2.frames": value(() => g),
        "IHTMLWindow2.defaultStatus": value(() => String(windowState.defaultStatus ?? ""), v => { windowState.defaultStatus = String(v ?? ""); }),
        "IHTMLWindow2.status": value(() => String(windowState.status ?? ""), v => { windowState.status = String(v ?? ""); }),
        "IHTMLWindow2.confirm": method(message => g.confirm(message)),
        "IHTMLWindow2.prompt": method((message, initial) => g.prompt(message, initial)),
        "IHTMLWindow2.setTimeout": method((code, ms) => g.setTimeout(hostFunction(code), ms)),
        "IHTMLWindow2.setInterval": method((code, ms) => g.setInterval(hostFunction(code), ms)),
        "IHTMLWindow2.Image": value(() => tagged({ create: (w, h) => { const i = g.document.createElement("img"); if (w !== undefined) i.width = w; if (h !== undefined) i.height = h; return i; } }, "IHTMLImageElementFactory")),
        "IHTMLWindow2.Option": value(() => tagged({ create: (text, v, d, s) => { const o = g.document.createElement("option"); if (text !== undefined) o.textContent = String(text); if (v !== undefined) o.setAttribute("value", String(v)); return o; } }, "IHTMLOptionElementFactory")),
        "IHTMLWindow2.opener": value(() => windowState.opener, v => { windowState.opener = v === undefined ? null : v; }),
        "IHTMLWindow2.name": value(() => g.name || "", v => { g.name = String(v); }),
        "IHTMLWindow2.parent": value(() => g),
        "IHTMLWindow2.self": value(() => g),
        "IHTMLWindow2.top": value(() => g),
        "IHTMLWindow2.window": value(() => g),
        "IHTMLWindow2.closed": constant(false),
        "IHTMLWindow2.navigate": method(url => { g.location.href = String(url); }),
        "IHTMLWindow2.event": value(() => g.event === undefined ? null : g.event),
        "IHTMLWindow2.clientInformation": value(() => g.navigator),
        "IHTMLWindow2.offscreenBuffering": value(() => "auto", () => {}),
        "IHTMLWindow2.showModalDialog": method((url, args, options) => showModalDialog(url, args, options)),
        /* TODO: showHelp opens no help viewer */
        "IHTMLWindow2.showHelp": method(() => {}),
        "IHTMLWindow2.moveTo": method(() => {}), "IHTMLWindow2.moveBy": method(() => {}),
        "IHTMLWindow2.resizeTo": method(() => {}), "IHTMLWindow2.resizeBy": method(() => {}),
        "IHTMLWindow2.toString": method(() => "[object Window]"),
        "IHTMLWindow3.screenLeft": value(() => 0), "IHTMLWindow3.screenTop": value(() => 0),
        "IHTMLWindow3.attachEvent": method((type, fn) => g.attachEvent(type, hostFunction(fn))),
        "IHTMLWindow3.detachEvent": method((type, fn) => g.detachEvent(type, hostFunction(fn))),
        "IHTMLWindow3.setTimeout": method((code, ms) => g.setTimeout(hostFunction(code), ms)),
        "IHTMLWindow3.setInterval": method((code, ms) => g.setInterval(hostFunction(code), ms)),
        "IHTMLWindow3.clipboardData": value(() => null),
        "IHTMLWindow3.showModelessDialog": method(() => null),
        "IHTMLWindow4.createPopup": method(() => null),
        "IHTMLWindow4.frameElement": value(() => null),
        "IHTMLWindow5.XMLHttpRequest": value(() => g.XMLHttpRequest ? tagged({ create: () => new g.XMLHttpRequest() }, "IHTMLXMLHttpRequestFactory") : null, () => {}),
        "IHTMLWindow6.XDomainRequest": value(() => null, () => {}),
        "IHTMLWindow6.maxConnectionsPerServer": constant(6),
        "IHTMLWindow6.postMessage": method(() => {}),
        "IHTMLWindow6.toStaticHTML": method(html => String(html).replace(/<script[\s\S]*?<\/script>/gi, "")),
        "IHTMLWindow6.msWriteProfilerMark": method(() => {}),
        "IHTMLWindow7.styleMedia": value(() => tagged({ type: "screen", matchMedium: () => false }, "IHTMLStyleMedia")),
        "IHTMLEventObj.srcElement": value(function () { return this.target && this.target.nodeType ? this.target : null; }),
        "IHTMLEventObj.returnValue": value(function () { return this.defaultPrevented ? false : null; }, function (v) { if (v === false) this.preventDefault(); }),
        "IHTMLEventObj.cancelBubble": value(function () { return !!this.__lntCancelBubble; }, function (v) { if (v) { this.__lntCancelBubble = true; this.stopPropagation(); } }),
        "IHTMLEventObj.fromElement": value(function () { return this.relatedTarget || null; }),
        "IHTMLEventObj.toElement": value(function () { return this.relatedTarget || null; }),
        "IHTMLEventObj.reason": constant(0),
        "IHTMLEventObj.qualifier": constant(""),
        "IHTMLEventObj.srcFilter": constant(null),
        "IHTMLEventObj.x": value(function () { return this.clientX || 0; }),
        "IHTMLEventObj.y": value(function () { return this.clientY || 0; }),
    };
    for (const name of ["altKey", "ctrlKey", "shiftKey"])
        compat["IHTMLEventObj." + name] = value(function () { return !!this[name]; });
    for (const name of ["keyCode", "button", "clientX", "clientY", "offsetX", "offsetY", "screenX", "screenY"])
        compat["IHTMLEventObj." + name] = value(function () { return this[name] || 0; });
    let uniqueSeed = 0;
    const bridge = (o, iface, name, kind, args) => {
        while (args.length && args[args.length - 1] === undefined)
            args.pop();
        const fix = compat[iface + "." + name];
        if (fix)
            return fix.call(o, kind, args);
        if (/^on[a-z]+$/i.test(name) && kind !== 0)
            return handlerProp(name.toLowerCase()).call(o, kind, args);
        if (o === null || o === undefined)
            missing();
        if (kind === 1) {
            if (!(name in Object(o)))
                missing();
            return o[name];
        }
        if (kind === 2 || kind === 3) {
            if (!(name in Object(o)))
                missing();
            o[name] = args[0];
            return undefined;
        }
        if (typeof o[name] !== "function")
            missing();
        return o[name](...args);
    };
    g.__lntBridge = (o, iface, name, kind, args) => {
        const result = bridge(o, iface, name, kind, args);
        if (o !== null && typeof o === "object" && o.nodeType === 1 && !/^on[a-z]+$/i.test(name)) {
            if (kind === 2 || kind === 3)
                propertyChanged(o, name);
            else if (kind === 0 && (name === "setAttribute" || name === "removeAttribute") && args.length)
                propertyChanged(o, String(args[0]));
        }
        return result;
    };

    let nextId = 1;
    g.__lntSerialize = () => {
        if (!document.documentElement)
            return "";
        for (const el of frameList())
            frameWindow(el);
        let fragment = "";
        try { fragment = pageUrl.hash.length > 1 ? decodeURIComponent(pageUrl.hash.slice(1)) : ""; } catch (e) {}
        const target = fragment && (document.getElementById(fragment) ||
                                    [...document.querySelectorAll("a[name]")].find(a => a.getAttribute("name") === fragment));
        if (target)
            target.setAttribute("data-lnt-target", "");
        const elements = [...document.querySelectorAll("*")];
        rendered = new Map();
        for (const el of elements) {
            if (!lntIds.has(el)) lntIds.set(el, String(nextId++));
            rendered.set(lntIds.get(el), el);
            el.setAttribute("data-lntid", lntIds.get(el));
            if (el.localName === "input") {
                const type = (el.getAttribute("type") || "text").toLowerCase();
                if (type === "checkbox" || type === "radio") { if (el.checked) el.setAttribute("checked", ""); else el.removeAttribute("checked"); }
                else if (el.value !== undefined && el.getAttribute("value") !== el.value) el.setAttribute("value", el.value);
            }
        }
        const html = "<!DOCTYPE html>" + document.documentElement.outerHTML;
        for (const el of elements)
            el.removeAttribute("data-lntid");
        if (target)
            target.removeAttribute("data-lnt-target");
        return html;
    };
})();
