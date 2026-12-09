import json, os, subprocess, sys, shlex
src = os.path.expanduser('~/mshtml-wt')
stub = os.path.expanduser('~/cppstub')
os.makedirs(stub, exist_ok=True)
open(os.path.join(stub, 'litehtml.h'), 'w').write('namespace litehtml { typedef long long uint_ptr; }\n')
db = json.load(open('/tmp/compdb.json'))
target = sys.argv[1]
e = next(x for x in db if x['file'].endswith(target))
args = shlex.split(e['command'])
inc = []
for i, a in enumerate(args):
    if a.startswith('-I'):
        p = a[2:] or args[i + 1]
        inc.append('-I' + (p if os.path.isabs(p) else os.path.join(e['directory'], p)))
    elif a.startswith('-D'):
        inc.append(a)
    elif a in ('-isystem',):
        p = args[i + 1]
        inc.append('-I' + (p if os.path.isabs(p) else os.path.join(e['directory'], p)))
cmd = ['cppcheck', '-I' + stub] + inc + ['--std=c++20', '--language=c++', '-D_VCRT_AMD64_INTRINSICS=1', '-D_VCRT_AMD64_CODEGEN=1', '-D_VCRT_X86_INTRINSICS=1', '-D_VCRT_X64_INTRINSICS=1',
    '-D_WIN32', '-D_WIN64', '-D_M_AMD64', '-D__x86_64__', '-D__clang__', '-D__GNUC__=4',
    '-D__has_cpp_attribute(x)=0', '-D__has_builtin(x)=0', '-D__has_attribute(x)=0', '-D__has_feature(x)=0',
    '--enable=warning,performance,portability', '--platform=win64', '--inline-suppr', '--quiet',
    os.path.join(src, target)]
r = subprocess.run(cmd, capture_output=True, text=True)
sys.stdout.write(r.stdout + r.stderr)
