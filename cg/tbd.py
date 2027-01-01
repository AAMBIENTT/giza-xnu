import re
s=open('home.c').read()+open('start.c').read()+open('init.c').read(); ext=' '.join(re.findall(r'extern ([^;]*);',s))
syms=set(re.findall(r'[ *](\w+)\(',ext))|set(re.findall(r'\bk(?:CT|CF)\w+',ext)); syms-={'void','int','S'}
L={'/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation':lambda x:re.match('k?CF',x),'/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics':lambda x:x.startswith('CG'),'/System/Library/Frameworks/CoreText.framework/CoreText':lambda x:re.match('k?CT',x)}
rest=set(syms)
for p,t in list(L.items())+[('/usr/lib/libSystem.B.dylib',None)]:
    y=sorted(x for x in rest if t is None or t(x)); rest-=set(y)
    if t is None: y+=['memcpy','memset','bzero','memset_pattern16','__chkstk_darwin','memmove']
    open(p.split('/')[-1]+'.tbd','w').write('--- !tapi-tbd-v3\narchs: [ arm64 ]\nplatform: ios\ninstall-name: %s\ncurrent-version: 1\ncompatibility-version: 1\nexports:\n  - archs: [ arm64 ]\n    symbols: [ %s ]\n...\n'%(p,', '.join(['_'+x for x in y]+(['dyld_stub_binder'] if t is None else []))))
