#!/usr/bin/env python3
# PROJECT:     LiberNT HTML document
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     Generate the script bridges of the mshtml dual interfaces from mshtml.idl
# COPYRIGHT:   Copyright 2026 Eitan Hadar

import re
import sys

STRING_TYPES = {'BSTR'}
SCALARS = {
    'LONG': 'VT_I4', 'long': 'VT_I4', 'int': 'VT_I4', 'BOOL': 'VT_I4', 'short': 'VT_I2', 'USHORT': 'VT_UI2',
    'ULONG': 'VT_UI4', 'DWORD': 'VT_UI4', 'float': 'VT_R4', 'double': 'VT_R8', 'ULONGLONG': 'VT_UI8',
    'LONGLONG': 'VT_I8', 'LONG_PTR': 'VT_I8', 'VARIANT_BOOL': 'VT_BOOL', 'BYTE': 'VT_UI1', 'DATE': 'VT_DATE',
}


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def split_top(text, sep):
    parts, depth, cur = [], 0, ''
    for ch in text:
        if ch in '([':
            depth += 1
        elif ch in ')]':
            depth -= 1
        if ch == sep and depth == 0:
            parts.append(cur)
            cur = ''
        else:
            cur += ch
    if cur.strip():
        parts.append(cur)
    return parts


def parse(path):
    text = strip_comments(open(path, encoding='latin-1').read())
    text = re.sub(r'\\\n', ' ', text)
    interfaces = {}
    for m in re.finditer(r'\[([^\[\]]*(?:\[[^\]]*\][^\[\]]*)*)\]\s*interface\s+(\w+)\s*:\s*(\w+)\s*\{', text):
        attrs, name, base = m.group(1), m.group(2), m.group(3)
        start = m.end()
        depth, i = 1, start
        while depth:
            if text[i] == '{':
                depth += 1
            elif text[i] == '}':
                depth -= 1
            i += 1
        body = text[start:i - 1]
        methods = []
        for mm in re.finditer(r'(?:\[([^;\]]*?)\]\s*)?HRESULT\s+(\w+)\s*\(([^;]*?)\)\s*;', body, flags=re.S):
            mattrs = [a.strip() for a in split_top(mm.group(1) or '', ',')]
            kind = 'Call'
            if 'propget' in mattrs:
                kind = 'Get'
            elif 'propput' in mattrs:
                kind = 'Put'
            elif 'propputref' in mattrs:
                kind = 'PutRef'
            params = []
            raw = mm.group(3).strip()
            if raw and raw != 'void':
                for p in split_top(raw, ','):
                    p = p.strip()
                    if p.endswith('*'):
                        p += ' p%d' % len(params)
                    pm = re.match(r'(?:\[([^\]]*)\])?\s*(.*?)\s*(\w+)\s*$', p, flags=re.S)
                    if not pm:
                        print('BAD', mm.group(2), repr(p), file=sys.stderr)
                        bad = True
                        continue
                    pattrs = [a.strip().split('(')[0] for a in (pm.group(1) or '').split(',')]
                    ptype = re.sub(r'\s+', ' ', pm.group(2)).replace(' *', '*').strip()
                    ptype = re.sub(r'^const ', '', ptype)
                    ptype = re.sub(r'^SAFEARRAY\(\w+\)', 'SAFEARRAY*', ptype)
                    params.append({'attrs': pattrs, 'type': ptype, 'name': pm.group(3)})
            methods.append({'kind': kind, 'name': mm.group(2), 'params': params})
        interfaces[name] = {'base': base, 'attrs': attrs, 'methods': methods}
    return interfaces


def chain(interfaces, name):
    out = []
    while name in interfaces:
        out.insert(0, name)
        name = interfaces[name]['base']
    return out if name == 'IDispatch' else None


def cxx_type(ptype):
    return ptype.replace('*', ' *').replace('  ', ' ')


def method_name(method):
    prefix = {'Get': 'get_', 'Put': 'put_', 'PutRef': 'putref_', 'Call': ''}[method['kind']]
    return prefix + method['name']


def emit_method(iface, method, known):
    params = method['params']
    decl = ', '.join(cxx_type(p['type']) + ' ' + p['name'] for p in params)
    lines = ['    STDMETHODIMP %s(%s) override' % (method_name(method), decl), '    {']
    ins, out = [], None
    for p in params:
        if 'out' in p['attrs']:
            if 'retval' not in p['attrs'] or out is not None:
                lines += ['        return BridgeUnsupported("%s", "%s");' % (iface, method_name(method)), '    }']
                return lines
            out = p
        else:
            ins.append(p)
    lines.append('        VARIANT Args[%d];' % max(len(ins), 1))
    for i, p in enumerate(ins):
        t = p['type']
        if t == 'VARIANT_BOOL':
            lines.append('        BridgeInBool(Args[%d], %s);' % (i, p['name']))
        elif t.endswith('*') and t[:-1] in known:
            lines.append('        BridgeInObject(Args[%d], %s);' % (i, p['name']))
        else:
            lines.append('        BridgeIn(Args[%d], %s);' % (i, p['name']))
    lines.append('        VARIANT Result;')
    lines.append('        VariantInit(&Result);')
    if out and out['type'].endswith('*'):
        lines.append('        if (!%s)' % out['name'])
        lines.append('            return E_POINTER;')
    lines.append('        HRESULT Status = m_BridgeOwner->Bridge("%s", "%s", BridgeKind::%s, Args, %d, &Result);'
                 % (iface, method['name'], method['kind'], len(ins)))
    if out is None:
        lines.append('        VariantClear(&Result);')
        lines.append('        return Status;')
    else:
        t = out['type'][:-1]
        if t == 'VARIANT_BOOL':
            lines.append('        return BridgeOutBool(Status, Result, %s);' % out['name'])
        elif t.endswith('*') and t[:-1] in known:
            lines.append('        return BridgeOutObject(Status, Result, __uuidof(%s), (void **)%s);' % (t[:-1], out['name']))
        else:
            lines.append('        return BridgeOut(Status, Result, %s);' % out['name'])
    lines.append('    }')
    return lines


def main():
    idl, output = sys.argv[1], sys.argv[2]
    skip = set(sys.argv[3:])
    interfaces = parse(idl)
    known = set(interfaces) | {'IDispatch', 'IUnknown'}
    out = ['/* Generated by genbridges.py from mshtml.idl: do not edit. */', '']
    table = []
    for name in sorted(interfaces):
        if name in skip:
            continue
        links = chain(interfaces, name)
        if not links:
            continue
        impl = 'BridgeImpl' + name
        out.append('class %s : public %s' % (impl, name))
        out.append('{')
        out.append('public:')
        out.append('    explicit %s(BridgeOwner *Owner) : m_BridgeOwner(Owner) {}' % impl)
        for link in links:
            for method in interfaces[link]['methods']:
                out += emit_method(name, method, known)
        out.append('')
        out.append('protected:')
        out.append('    BridgeOwner *m_BridgeOwner;')
        out.append('};')
        out.append('')
        cls = 'Bridge' + name
        out.append('class %s : public %s, public BridgeBase' % (cls, impl))
        out.append('{')
        out.append('public:')
        out.append('    explicit %s(BridgeOwner *Owner) : %s(Owner), m_Owner(Owner) {}' % (cls, impl))
        out.append('    IUnknown *Unknown() override { return static_cast<%s *>(this); }' % name)
        out.append('    STDMETHODIMP QueryInterface(REFIID Iid, void **Object) override { return m_Owner->BridgeQueryInterface(Iid, Object); }')
        out.append('    STDMETHODIMP_(ULONG) AddRef() override { return m_Owner->BridgeAddRef(); }')
        out.append('    STDMETHODIMP_(ULONG) Release() override { return m_Owner->BridgeRelease(); }')
        out.append('    STDMETHODIMP GetTypeInfoCount(UINT *Count) override { return BridgeTypeInfoCount(Count); }')
        out.append('    STDMETHODIMP GetTypeInfo(UINT Index, LCID, ITypeInfo **Info) override { return BridgeTypeInfo(__uuidof(%s), Index, Info); }' % name)
        out.append('    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR *Names, UINT Count, LCID, DISPID *Ids) override { return BridgeIds(__uuidof(%s), Names, Count, Ids); }' % name)
        out.append('    STDMETHODIMP Invoke(DISPID Id, REFIID, LCID, WORD Flags, DISPPARAMS *Params, VARIANT *Result, EXCEPINFO *Exception, UINT *ArgError) override')
        out.append('    {')
        out.append('        return BridgeInvoke(static_cast<%s *>(this), __uuidof(%s), Id, Flags, Params, Result, Exception, ArgError);' % (name, name))
        out.append('    }')
        out.append('')
        out.append('private:')
        out.append('    BridgeOwner *m_Owner;')
        out.append('};')
        out.append('')
        table.append(name)
    out.append('#define LNTWEB_BRIDGES(X) \\')
    out += ['    X(%s) \\' % n for n in table[:-1]]
    out.append('    X(%s)' % table[-1])
    out.append('')
    open(output, 'w', newline='\n').write('\n'.join(out))
    print(len(table), 'bridges')


main()
