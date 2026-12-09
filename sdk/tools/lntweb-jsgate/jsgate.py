#!/usr/bin/env python3
# PROJECT:     LiberNT HTML document
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     JS gate of lntweb: Wine's documentmode, es5, jstest and events pages run against the tree's
#              bootstrap.js and linkedom with native stubs, the engine pins of jspins/ and the page pins of
#              pagepins/<modes>-<name>.js (run once in each listed document mode)
# COPYRIGHT:   Copyright 2026 Eitan Hadar
#
# Usage: jsgate.py [--accept]
#   LNT_SRC names the source tree (default: the tree holding this script). The working directory holds qrun
#   (built from qrun.c and sdk/lib/3rdparty/quickjs: quickjs.c libregexp.c libunicode.c dtoa.c, -lm -lpthread)
#   and is JSGATE_HOME, or ~/lntqrun. Without --accept the run is compared with gate.base next to this script:
#   PASS when no check fails that does not fail in the baseline (the fixed ones are counted; a failing check of
#   a test that stopped with an exception in the baseline, or of a page that gave no result, is surfaced, not
#   new). With --accept the current result becomes gate.base; accept it only when the previous run showed
#   0 new failures and renamed failures pair 1:1 (pairmap.py).

import atexit, collections, json, os, re, shutil, subprocess, sys, tempfile

home = (os.environ.get("JSGATE_HOME") or os.path.expanduser("~/lntqrun")).rstrip("/") + "/"
q = home
tree = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
src = os.environ.get("LNT_SRC") or tree
if not src.endswith("/"):
    src += "/"
tdir = src + "modules/rostests/winetests/mshtml/"
SESSION_UA_STUB = ("sessionUserAgent: mode => { let v = Number(mode) === 5 ? 7 : Number(mode);"
                   " if (!(v >= 7 && v <= 11)) return \"Mozilla/5.0 (Windows NT 10.0; Win64; x64)\";"
                   " return \"Mozilla/\" + (v < 9 ? \"4.0\" : \"5.0\") + \" (\" + (v < 11 ? \"compatible; MSIE \" + v + \".0; \" : \"\") +"
                   " \"Windows NT 10.0; Win64; x64; Trident/7.0\" + (v >= 11 ? \"; rv:11.0) like Gecko\" : \")\"); },")
STATE_STUB = ("state: (() => { let level = 0; const set = s => { const n = s === \"interactive\" ? 1 : 2; if (n <= level) return;"
              " if (n === 2 && level < 1) set(\"interactive\"); level = n; if (typeof __lntTiming === \"function\") __lntTiming(s); };"
              " return s => { if (s === \"interactive\" || s === \"complete\") set(s); }; })(),")
GETVT_STUB = ("nullDisp: null, getVT: v => v === undefined ? \"VT_EMPTY\" : v === null ? \"VT_NULL\" : typeof v === \"boolean\" ? \"VT_BOOL\" :"
              " typeof v === \"number\" ? (v >= -2147483648 && v <= 2147483647 && v === (v | 0) ? \"VT_I4\" : \"VT_R8\") :"
              " typeof v === \"string\" ? \"VT_BSTR\" : \"VT_DISPATCH\",")
STORAGE_STUB = ("storage: (() => { const areas = new Map(); return (op, name, key, value, index) => {"
                " const area = areas.get(String(name)) || (areas.set(String(name), []), areas.get(String(name)));"
                " const k = key === undefined ? \"\" : String(key), i = area.findIndex(e => e[0] === k);"
                " switch (op) {"
                " case 0: return area.length;"
                " case 1: return index >= 0 && index < area.length ? area[index][0] : null;"
                " case 2: return i >= 0 ? area[i][1] : null;"
                " case 3: { const v = value === undefined ? \"\" : String(value); if (i >= 0) area[i][1] = v; else area.push([k, v]); return undefined; }"
                " case 4: if (i >= 0) area.splice(i, 1); return undefined;"
                " case 5: area.length = 0; return undefined;"
                " case 6: return 5000000 - area.reduce((n, e) => n + e[0].length + e[1].length, 0);"
                " } throw new TypeError(\"bad storage operation\"); }; })(),")
NATIVE_STUBS = [
    ("storage: () => null,", STORAGE_STUB),
    ("userAgent: \"Mozilla/4.0 (compatible; MSIE 7.0)\",", "userAgent: \"Mozilla/5.0 (Windows NT 10.0; Win64; x64)\", " + SESSION_UA_STUB),
    ("state: () => {},", STATE_STUB),
    ("nullDisp: null,", GETVT_STUB),
]
scratch = os.path.dirname(os.path.abspath(__file__))


def wrapper():
    text = open(src + "dll/win32/lntweb/script.cpp", encoding="utf-8").read()
    m = re.search(r'Text = ("\(function \(.*?\);");', text, re.S)
    if not m:
        sys.exit("jsgate: cannot find the EvalResource wrapper in script.cpp")
    stmt = m.group(1)
    head, tail = stmt.split("+ Text +", 1)
    lit = lambda s: "".join(json.loads('"' + x + '"') for x in re.findall(r'"((?:[^"\\]|\\.)*)"', s))
    pre, post = lit(head), lit(tail)
    if not pre.startswith("(function (") or not post.startswith("\n})("):
        sys.exit("jsgate: unexpected wrapper shape: %r ... %r" % (pre, post))
    return pre, post


def layout_prefix():
    gen = src + "dll/win32/lntweb/genbridges.py"
    if "def layout(argv):" not in open(gen, encoding="utf-8").read():
        return ""
    import glob
    mshtml = sorted(glob.glob(src + "dll/win32/mshtml/*.c")), sorted(glob.glob(src + "dll/win32/mshtml/*.idl"))
    out = q + "lyt_%d.json" % os.getpid()
    subprocess.run([sys.executable, gen, "--layout", out] + mshtml[0] + ["--", src + "sdk/include/psdk/mshtml.idl"] + mshtml[1], capture_output=True, check=True)
    return "globalThis.__lntIeLayout = " + open(out, encoding="utf-8").read() + ";\n"


def run(args):
    try:
        r = subprocess.run([q + "qrun"] + args, capture_output=True, text=True, timeout=300)
        return r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        return "TIMEOUT"


def summarize(name, out, result_re):
    fails = [l[len("FAIL: "):] for l in out.split("\n") if l.startswith("FAIL: ")]
    m = None
    for l in out.split("\n"):
        mm = re.search(result_re, l)
        if mm:
            m = mm
    if not m:
        exc = [l for l in out.split("\n") if "EXCEPTION" in l or l == "TIMEOUT"]
        fails.append("NO RESULT " + (exc[-1] if exc else out.strip().split("\n")[-1] if out.strip() else "empty"))
        return name, None, None, fails
    return name, int(m.group(1)), int(m.group(2)), fails


def main():
    pre, post = wrapper()
    wrap = lambda t: pre + t + post
    bs = layout_prefix() + wrap(open(src + "dll/win32/lntweb/bootstrap.js", encoding="utf-8").read())
    ld = wrap(open(src + "sdk/lib/3rdparty/linkedom/linkedom.js", encoding="utf-8").read())
    open(q + "gate_bs.js", "w", encoding="utf-8").write(bs)
    open(q + "gate_ld.js", "w", encoding="utf-8").write(ld)
    results = []
    gen = tempfile.mkdtemp(prefix="jsgate_")
    atexit.register(shutil.rmtree, gen, True)
    for page in ["jstest.html", "exectest.html", "events.html"]:
        subprocess.run([sys.executable, scratch + "/mkh2.py", page, gen], capture_output=True, check=True)
        base = page.split(".")[0]
        shutil.move(os.path.join(gen, "pre2.js"), q + "gate_pre_" + base + ".js")
        shutil.move(os.path.join(gen, "run2.js"), q + "gate_run_" + base + ".js")
        out = run([q + "gate_pre_" + base + ".js", q + "gate_bs.js", q + "gate_ld.js", q + "gate_run_" + base + ".js"])
        open(q + "gate_" + base + ".out", "w").write(out)
        results.append(summarize(base, out, r"^oks=(\d+) fails=(\d+)"))

    stub = open(scratch + "/native-stubs.js", encoding="utf-8").read()
    for old, new in NATIVE_STUBS:
        if stub.count(old) != 1:
            print("GATE FAIL: stub anchor %r found %d times in native-stubs.js" % (old, stub.count(old)))
            return 1
        stub = stub.replace(old, new)
    files = {"winetest.js": open(tdir + "winetest.js", encoding="utf-8").read() + "\nvar __at = async_test; async_test = function(n, f) { if (SKIP.indexOf(n) < 0) __at(n, f); };\nguard = function(f) { return function() { try { f(); } catch(e) { ok(false, \"Got exception \" + (e && e.message ? e.message : e)); external.trace(\"STACK \" + (e && e.stack)); if(\"tests\" in window) next_test(); } }; };\n".replace("SKIP", json.dumps(["iframe_doc_mode", "script_load", "storage events", "postMessage", "postMessage targetOrigin", "window own props"])),
             "documentmode.js": open(tdir + "documentmode.js", encoding="utf-8").read()}
    for opt, mode in [("0", None), ("5", "5"), ("5", "6"), ("7", "7"), ("8", "8"), ("9", "9"), ("10", "10;abc"), ("11", "11"), ("11", "edge;123")]:
        html = ("<!DOCTYPE html>\n" if mode else "") + "<html>\n  <head>\n    " + \
            ("<meta http-equiv=\"x-ua-compatible\" content=\"Ie=" + mode + "\">" if mode else "") + \
            "\n    <script src=\"winetest.js\" type=\"text/javascript\"></script>\n    <script src=\"documentmode.js\" type=\"text/javascript\"></script>\n  </head>\n  <body onload=\"run_tests();\">\n  </body>\n</html>\n"
        tail = ('__lntLoad(__HTML, "http://winetest.example.org/index.html?%s", { mimeName: "HTML Document" });\n' % opt +
                'Object.defineProperty(globalThis, "external", { configurable: true, get: () => __external });\n'
                '__lntRunScripts();\n'
                'try { __lntReady(); } catch (e) { __print("READY EXC " + e + e.stack); }\n'
                'for (let i = 0; i < __timers.length && i < 400; i++) { try { __lntFire(__timers[i]); } catch (e) { __print("TIMER EXC " + e); } }\n'
                '__print("RESULT oks=" + __oks + " fails=" + __fails);\n')
        body = stub + "\n__external.getExpectedMimeType = m => \"HTML Document\";\nvar __FILES = " + json.dumps(files) + ";\nvar __HTML = " + json.dumps(html) + ";\n" + bs + ld + tail
        name = "dm_%s_%s" % (opt, (mode or "q").replace(";", "_"))
        open(q + "gate_" + name + ".js", "w", encoding="utf-8").write(body)
        out = run([q + "gate_" + name + ".js"])
        open(q + "gate_" + name + ".out", "w").write(out)
        results.append(summarize(name, out, r"^RESULT oks=(\d+) fails=(\d+)"))

    files5 = {"winetest.js": files["winetest.js"], "es5.js": open(tdir + "es5.js", encoding="utf-8").read()}
    html5 = "<!DOCTYPE html>\n<html>\n  <head>\n    <meta http-equiv=\"x-ua-compatible\" content=\"Ie=11\">\n    <script src=\"winetest.js\" type=\"text/javascript\"></script>\n    <script src=\"es5.js\" type=\"text/javascript\"></script>\n  </head>\n  <body onload=\"run_tests();\">\n  </body>\n</html>\n"
    tail5 = tail.replace("index.html?11", "index.html")
    body = stub + "\n__external.getExpectedMimeType = m => \"HTML Document\";\nvar __FILES = " + json.dumps(files5) + ";\nvar __HTML = " + json.dumps(html5) + ";\n" + bs + ld + tail5
    open(q + "gate_es5_11.js", "w", encoding="utf-8").write(body)
    out = run([q + "gate_es5_11.js"])
    open(q + "gate_es5_11.out", "w").write(out)
    results.append(summarize("es5_11", out, r"^RESULT oks=(\d+) fails=(\d+)"))

    # page pins: pagepins/<modes>-<name>.js is a winetest page script run once in each of the comma separated
    # document modes, as check <name>_<mode>
    pages = scratch + "/pagepins"
    for pin in sorted(os.listdir(pages)) if os.path.isdir(pages) else []:
        if not pin.endswith(".js"):
            continue
        modes, name = pin[:-3].split("-", 1)
        for mode in modes.split(","):
            files = {"winetest.js": open(tdir + "winetest.js", encoding="utf-8").read(),
                     name + ".js": open(pages + "/" + pin, encoding="utf-8").read()}
            html = ("<!DOCTYPE html>\n<html>\n  <head>\n    <meta http-equiv=\"x-ua-compatible\" content=\"Ie=" + mode + "\">"
                    "\n    <script src=\"winetest.js\" type=\"text/javascript\"></script>\n    <script src=\"" + name + ".js\" type=\"text/javascript\"></script>"
                    "\n  </head>\n  <body onload=\"run_tests();\">\n  </body>\n</html>\n")
            tail = ('__lntLoad(__HTML, "http://winetest.example.org/index.html", {});\n__lntRunScripts();\n'
                    'try { __lntReady(); } catch (e) { __print("READY EXC " + e + e.stack); }\n'
                    '__print("RESULT oks=" + __oks + " fails=" + __fails);\n')
            test = name + "_" + mode
            open(q + "gate_" + test + ".js", "w", encoding="utf-8").write(stub + "\nvar __FILES = " + json.dumps(files) + ";\nvar __HTML = " + json.dumps(html) + ";\n" + bs + ld + tail)
            out = run([q + "gate_" + test + ".js"])
            open(q + "gate_" + test + ".out", "w").write(out)
            results.append(summarize(test, out, r"^RESULT oks=(\d+) fails=(\d+)"))

    stream = r"""
var __now = 0, __tq = [], __seq = 0, __streams = {}, __written = {}, __events = [], __reported = false;
__lnt.setTimer = (id, ms) => { __tq.push({ id, at: __now + (Number(ms) || 0), seq: __seq++ }); };
__lnt.clearTimer = id => { __tq = __tq.filter(t => t.id !== id); };
__lnt.request = (method, url, headers, body, id, scriptText) => {
  const m = /jsstream\.php\?(.*)$/.exec(String(url));
  if (!(id > 0)) return null;
  if (!m) { const b = String(url).split("/").pop(); __events.push(() => __lntRequestDone(id, b in __FILES ? { status: 200, headers: "", body: __FILES[b] } : null)); return true; }
  if (m[1] in __written) __events.push(() => __lntRequestDone(id, { status: 200, headers: "", body: __written[m[1]] }));
  else __streams[m[1]] = id;
  return true;
};
__external.writeStream = (name, data) => {
  if (name in __streams) { const id = __streams[name]; delete __streams[name]; __events.push(() => __lntRequestDone(id, { status: 200, headers: "", body: data })); }
  else __written[name] = data;
};
__external.reportSuccess = () => { __reported = true; };
"""
    filesa = {"winetest.js": open(tdir + "winetest.js", encoding="utf-8").read(), "asyncscriptload.js": open(tdir + "asyncscriptload.js", encoding="utf-8").read()}
    htmla = "<!DOCTYPE html>\n<html>\n  <head>\n    <meta http-equiv=\"x-ua-compatible\" content=\"Ie=9\">\n    <script src=\"winetest.js\" type=\"text/javascript\"></script>\n    <script src=\"asyncscriptload.js\" type=\"text/javascript\"></script>\n  </head>\n  <body onload=\"run_tests();\">\n  </body>\n</html>\n"
    taila = ('__lntLoad(__HTML, "http://winetest.example.org/index.html?asyncscriptload.js", { mimeName: "HTML Document" });\n'
             'Object.defineProperty(globalThis, "external", { configurable: true, get: () => __external });\n'
             '__lntRunScripts();\n'
             'try { __lntReady(); } catch (e) { __print("READY EXC " + e + e.stack); }\n'
             'for (let i = 0; i < 2000; i++) {\n'
             '  if (__events.length) { const f = __events.shift(); try { f(); } catch (e) { __print("EVENT EXC " + e); } continue; }\n'
             '  if (!__tq.length) break;\n'
             '  __tq.sort((a, b) => a.at - b.at || a.seq - b.seq); const t = __tq.shift(); __now = Math.max(__now, t.at);\n'
             '  try { __lntFire(t.id); } catch (e) { __print("TIMER EXC " + e); }\n'
             '}\n'
             'if (!__reported) { __fails++; __print("FAIL: run_tests did not finish; pending streams " + Object.keys(__streams)); }\n'
             '__print("RESULT oks=" + __oks + " fails=" + __fails);\n')
    body = stub + stream + "\nvar __FILES = " + json.dumps(filesa) + ";\nvar __HTML = " + json.dumps(htmla) + ";\n" + bs + ld + taila
    open(q + "gate_async_9.js", "w", encoding="utf-8").write(body)
    out = run([q + "gate_async_9.js"])
    open(q + "gate_async_9.out", "w").write(out)
    results.append(summarize("async_9", out, r"^RESULT oks=(\d+) fails=(\d+)"))

    pins = scratch + "/jspins"
    for pin in sorted(os.listdir(pins)) if os.path.isdir(pins) else []:
        if pin.endswith(".js"):
            out = run([pins + "/" + pin])
            results.append(summarize("pin_" + pin[:-3], out, r"^RESULT oks=(\d+) fails=(\d+)"))

    lines = []
    for name, oks, fails, msgs in results:
        lines.append("TEST %s oks=%s fails=%s" % (name, oks, fails))
    for name, oks, fails, msgs in results:
        for msg in msgs:
            lines.append("FAIL %s\t%s" % (name, msg))
    open(q + "gate.out", "w", encoding="utf-8").write("\n".join(lines) + "\n")
    for name, oks, fails, msgs in results:
        print("%-16s oks=%s fails=%s" % (name, oks, fails))

    if "--accept" in sys.argv:
        open(scratch + "/gate.base", "w", encoding="utf-8").write("\n".join(lines) + "\n")
        print("GATE baseline updated")
        return 0
    if not os.path.exists(scratch + "/gate.base"):
        print("GATE FAIL: no baseline; run with --accept")
        return 1
    base = collections.Counter(l for l in open(scratch + "/gate.base", encoding="utf-8").read().split("\n") if l.startswith("FAIL "))
    cur = collections.Counter(l for l in lines if l.startswith("FAIL "))
    new = cur - base
    fixed = base - cur

    def test_of(line):
        m = re.search(r":\s*([\w .\-()]+?):\s", line[5:])
        return line[5:].split("\t", 1)[0], (m.group(1) if m else "")

    # a test that stopped with an exception, or a page that gave no result, hid its own checks: failing
    # checks it reaches now are progress and not regressions
    masked, dead = set(), set()
    for l in fixed.elements():
        cfg, test = test_of(l)
        if "Got exception" in l:
            masked.add((cfg, test))
        if "NO RESULT" in l:
            dead.add(cfg)
    surfaced = [l for l in new.elements() if test_of(l)[0] in dead or test_of(l) in masked]
    for l in surfaced:
        new[l] -= 1
        if not new[l]:
            del new[l]
    if surfaced:
        print("surfaced (their test stopped with an exception before): %d" % len(surfaced))
    print("fixed since baseline: %d" % sum(fixed.values()))
    if new:
        print("GATE FAIL: %d new failing checks" % sum(new.values()))
        for l in sorted(new.elements()):
            print("  " + l[5:])
        return 1
    print("GATE PASS")
    return 0


sys.exit(main())
