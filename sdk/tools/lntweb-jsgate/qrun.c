#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "quickjs.h"

static JSValue js_kw(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) { JS_SetKeywordPropertyNamesForbidden(ctx, argc && JS_ToBool(ctx, argv[0]) > 0); JS_SetIndirectEvalScope(ctx, argc && JS_ToBool(ctx, argv[0]) > 0); JS_SetLegacyArguments(ctx, argc && JS_ToBool(ctx, argv[0]) > 0); return JS_UNDEFINED; }
static JSValue js_deletehook(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) { if (argc >= 2) JS_SetDeleteHook(ctx, argv[0], argv[1]); return JS_UNDEFINED; }
static JSValue js_jscriptfunctions(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) { JS_SetJScriptFunctions(ctx, argc && JS_ToBool(ctx, argv[0]) > 0); return JS_UNDEFINED; }
static JSValue js_typeofunknown(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) { if (!argc) return JS_UNDEFINED; JS_SetTypeofUnknown(ctx, argv[0]); return JS_DupValue(ctx, argv[0]); }
static JSValue js_hostmethod(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv) { if (argc) JS_SetIsHostObject(ctx, argv[0]); return JS_UNDEFINED; }
static JSValue js_print(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    for (int i = 0; i < argc; i++) {
        const char *s = JS_ToCString(ctx, argv[i]);
        printf("%s%s", i ? " " : "", s ? s : "<?>");
        JS_FreeCString(ctx, s);
    }
    printf("\n");
    return JS_UNDEFINED;
}

int main(int argc, char **argv)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JS_SetTypedArrayCallable(ctx, true); JS_SetDatePrototypeDate(ctx); JS_SetFunctionCaller(ctx, true);
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "print", JS_NewCFunction(ctx, js_print, "print", 1));
    JS_SetPropertyStr(ctx, global, "__keywordNames", JS_NewCFunction(ctx, js_kw, "__keywordNames", 1));
    JS_SetPropertyStr(ctx, global, "__jscriptFunctions", JS_NewCFunction(ctx, js_jscriptfunctions, "__jscriptFunctions", 1));
    JS_SetPropertyStr(ctx, global, "__typeofUnknown", JS_NewCFunction(ctx, js_typeofunknown, "__typeofUnknown", 1));
    JS_SetPropertyStr(ctx, global, "__hostMethod", JS_NewCFunction(ctx, js_hostmethod, "__hostMethod", 1));
    JS_SetPropertyStr(ctx, global, "__deleteHook", JS_NewCFunction(ctx, js_deletehook, "__deleteHook", 2));
    JS_FreeValue(ctx, global);
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) { perror(argv[i]); return 1; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *buf = malloc(n + 1);
        fread(buf, 1, n, f);
        buf[n] = 0;
        fclose(f);
        JSValue r = JS_Eval(ctx, buf, n, argv[i], JS_EVAL_TYPE_GLOBAL);
        if (JS_IsException(r)) {
            JSValue e = JS_GetException(ctx);
            const char *s = JS_ToCString(ctx, e);
            JSValue st = JS_GetPropertyStr(ctx, e, "stack");
            const char *ss = JS_ToCString(ctx, st);
            printf("EXCEPTION in %s: %s\n%s\n", argv[i], s, ss ? ss : "");
            return 2;
        }
        JS_FreeValue(ctx, r);
        free(buf);
    }
    return 0;
}
