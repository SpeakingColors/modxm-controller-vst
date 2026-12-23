#!/bin/sh
# Builds docs/mockup/index.html: the plugin window as a web page in one file. Needs Emscripten (emcc) and Python.
set -e; cd "$(dirname "$0")/.."; out=${TMPDIR:-/tmp}/modxm-mockup; mkdir -p "$out"
emcc -std=c++17 -O2 -s SINGLE_FILE=1 -s ALLOW_MEMORY_GROWTH=1 -s EXPORTED_RUNTIME_METHODS=UTF8ToString,HEAPF32,HEAPU8 --embed-file data@/data tools/mockup/main.cpp -o "$out/m.js"
python3 - "$out/m.js" <<'P'
import base64,sys
b=lambda p,m:'data:%s;base64,%s'%(m,base64.b64encode(open(p,'rb').read()).decode())
s=open('tools/mockup/shell.html').read()
for k,v in {'@F400@':b('assets/fonts/RobotoCondensed-Regular.ttf','font/ttf'),'@F500@':b('assets/fonts/RobotoCondensed-Medium.ttf','font/ttf'),'@F700@':b('assets/fonts/RobotoCondensed-Bold.ttf','font/ttf'),'@WL@':b('assets/wood/wood-left.jpg','image/jpeg'),'@WR@':b('assets/wood/wood-right.jpg','image/jpeg'),'@CAT@':b('assets/cat-head.svg','image/svg+xml'),'@JS@':open(sys.argv[1]).read().replace('</script','<\\/script')}.items(): s=s.replace(k,v)
open('docs/mockup/index.html','w').write(s); print(len(s)//1024,'KB')
P
