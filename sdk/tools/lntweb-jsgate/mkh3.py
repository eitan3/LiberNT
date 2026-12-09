import json, os, sys, glob
src = open(os.path.dirname(os.path.abspath(__file__)) + "/mkh2.py").read()
home = os.path.expanduser("~")
wt = home + "/mshtml-wt/modules/rostests/winetests/mshtml/"
name = sys.argv[1]
mode = sys.argv[2] if len(sys.argv) > 2 else "11"
html = '<!DOCTYPE html>\n<html><head><meta http-equiv="x-ua-compatible" content="IE=%s" /><script src="winetest.js" type="text/javascript"></script><script type="text/javascript" src="%s"></script></head><body onload="run_tests();"></body></html>' % (mode, name)
if name.endswith(".html"):
    html = open(wt + name).read()
elif mode == "quirks":
    html = '<html><head><script src="winetest.js" type="text/javascript"></script><script type="text/javascript" src="%s"></script></head><body onload="run_tests();"></body></html>' % name
files = {}
for f in glob.glob(wt + "*.js"):
    files[os.path.basename(f)] = open(f, errors="replace").read()
stubs = r"""
if (typeof URL === "undefined") globalThis.URL = class URL { constructor(u, b) { this.href = String(u); } toString() { return this.href; } };
if (typeof URLSearchParams === "undefined") globalThis.URLSearchParams = class URLSearchParams { constructor() {} get() { return null; } };
if (typeof Intl === "undefined") globalThis.Intl = { DateTimeFormat: class { format(d) { return String(d); } resolvedOptions() { return { timeZone: "UTC" }; } }, NumberFormat: class { format(n) { return String(n); } }, Collator: class { compare(a, b) { return a < b ? -1 : a > b ? 1 : 0; } } };
"""
pre = src.split('pre = r"""', 1)[1].split('""" %', 1)[0]
pre = pre.replace("  measure: () => null,", "  hostMethod: f => typeof __hostMethod === \"function\" ? __hostMethod(f) : undefined, keywordNames: f => typeof __keywordNames === \"function\" ? __keywordNames(f) : undefined, legacyScript: f => typeof __keywordNames === \"function\" ? __keywordNames(f) : undefined, deleteHook: (o, f) => typeof __deleteHook === \"function\" ? __deleteHook(o, f) : undefined, jscriptFunctions: f => typeof __jscriptFunctions === \"function\" ? __jscriptFunctions(f) : undefined, typeofUnknown: f => typeof __typeofUnknown === \"function\" ? __typeofUnknown(f) : undefined, measure: () => null,")
pre = stubs + pre.replace("var __external = {", "var __external = {\n  nullDisp: null, testHostContext: () => function () {},")
d = home + "/lntqrun/"
open(d + "pre3.js", "w").write(pre % (json.dumps(files), json.dumps(html)))
