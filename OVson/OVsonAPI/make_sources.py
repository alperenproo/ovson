import os
files = []
for root, dirs, fnames in os.walk('src'):
    for fn in fnames:
        if fn.endswith('.java'):
            p = os.path.join(root, fn).replace('\\\\', '/')
            files.append(chr(34) + p + chr(34))
with open('sources.txt', 'w', encoding='utf-8') as fp:
    fp.write('\n'.join(files))
print(f'Wrote {len(files)} files')
