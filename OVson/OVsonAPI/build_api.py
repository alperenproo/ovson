import os, subprocess, sys, zipfile, shutil

files = []
for root, dirs, fnames in os.walk('src'):
    for fn in fnames:
        if fn.endswith('.java'):
            p = os.path.join(root, fn).replace(chr(92), '/')
            files.append(chr(34) + p + chr(34))
with open('sources.txt', 'w', encoding='utf-8') as fp:
    fp.write(chr(10).join(files))
print(f'Wrote {len(files)} files to sources.txt')

shutil.rmtree(os.path.join('bin', 'net'), ignore_errors=True)

res = subprocess.run(['javac', '--release', '8', '-cp', 'lib/asm.jar;lib/asm-tree.jar', '-d', 'bin', '@sources.txt'], capture_output=True, text=True)
print(res.stdout)
print(res.stderr)
if res.returncode != 0:
    print('Javac failed!')
    sys.exit(1)

for root, dirs, fnames in os.walk('src'):
    for fn in fnames:
        if not fn.endswith('.java'):
            src_path = os.path.join(root, fn)
            dst_path = os.path.join('bin', os.path.relpath(src_path, 'src'))
            os.makedirs(os.path.dirname(dst_path), exist_ok=True)
            shutil.copy2(src_path, dst_path)
print('Copied resources into bin')

for lib in ['lib/asm.jar', 'lib/asm-tree.jar']:
    with zipfile.ZipFile(lib, 'r') as zf:
        zf.extractall('bin')
print('Extracted ASM libraries into bin')

for root, dirs, fnames in os.walk('bin'):
    for fn in fnames:
        if fn == 'module-info.class':
            os.remove(os.path.join(root, fn))

res2 = subprocess.run(['jar', 'cf', 'OVsonAPI.jar', '-C', 'bin', '.'], capture_output=True, text=True)
print('Jar return code:', res2.returncode)

shutil.copy2('OVsonAPI.jar', '../OVsonAPI.jar')
print('Copied OVsonAPI.jar to the project root (embedded into OVson.dll)')

if '--no-deploy' not in sys.argv:
    appdata = os.path.expandvars(r'%LOCALAPPDATA%\OVson')
    os.makedirs(appdata, exist_ok=True)
    for src, dst in (('OVsonAPI.jar', 'OVsonAPI.jar'), ('lib/asm.jar', 'asm.jar'), ('lib/asm-tree.jar', 'asm-tree.jar')):
        try:
            shutil.copy2(src, os.path.join(appdata, dst))
        except OSError as e:
            print('  could not deploy ' + dst + ' (game running?): ' + str(e))
    print('Deployed to %LOCALAPPDATA%\OVson')

def make_header(class_path, var_name, header_path):
    with open(class_path, 'rb') as f:
        data = f.read()
    nl = chr(10)
    lines = ['#pragma once' + nl + '#include <cstddef>' + nl + 'static const unsigned char ' + var_name + '_class[] = {' + nl]
    for i in range(0, len(data), 16):
        chunk = data[i:i+16]
        hex_str = ', '.join('0x{:02x}'.format(b) for b in chunk)
        lines.append('    ' + hex_str + ',' + nl)
    lines.append('};' + nl)
    lines.append('static const size_t ' + var_name + '_class_len = ' + str(len(data)) + ';' + nl)
    with open(header_path, 'w') as f:
        f.writelines(lines)
    print('Generated ' + header_path + ' (' + str(len(data)) + ' bytes)')

os.makedirs('build/loader', exist_ok=True)
res3 = subprocess.run(['javac', '--release', '8', '-d', 'build/loader', 'loader/net/ovson/loader/OVsonApiClassLoader.java'], capture_output=True, text=True)
if res3.returncode != 0:
    print(res3.stderr)
    print('Loader javac failed!')
    sys.exit(1)
make_header('build/loader/net/ovson/loader/OVsonApiClassLoader.class', 'OVsonApiClassLoader', '../OVson/Plugins/ApiClassLoader_bytes.h')

make_header('bin/net/ovson/api/hook/HitboxHook.class', 'HitboxHook', '../OVson/JavaHook/HitboxHook_bytes.h')
make_header('bin/net/ovson/api/hook/WorldRenderHook.class', 'WorldRenderHook', '../OVson/JavaHook/WorldRenderHook_bytes.h')
make_header('bin/net/ovson/api/hook/NametagHook.class', 'NametagHook', '../OVson/JavaHook/NametagHook_bytes.h')
make_header('bin/net/ovson/api/hook/CullHook.class', 'CullHook', '../OVson/JavaHook/CullHook_bytes.h')
for _nested in ('CullHook$Target', 'CullHook$1'):
    make_header('bin/net/ovson/api/hook/' + _nested + '.class', _nested.replace('$', '_'),
                '../OVson/JavaHook/' + _nested.replace('$', '_') + '_bytes.h')
make_header('bin/net/ovson/api/hook/RenderManagerTransformer.class', 'RenderManagerTransformer', '../OVson/JavaHook/RenderManagerTransformer_bytes.h')

print('SUCCESS!')
