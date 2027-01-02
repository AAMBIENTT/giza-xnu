import re,sys
s=open(sys.argv[1]).read(); s=re.sub(r'/\*.*?\*/','',s,flags=re.S); ext=' '.join(re.findall(r'extern ([^;]*);',s)); syms=set(re.findall(r'[ *](\w+)\(',ext))|set(re.findall(r'\b(?:__stdoutp|mach_task_self_|k(?:CT|CF)\w+)',ext)); syms={x for x in syms if re.match('[a-zA-Z_]',x)}-{'void','int'}
L=[('/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation','k?CF'),('/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics','CG'),('/System/Library/Frameworks/CoreText.framework/CoreText','k?CT'),('/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit','IO'),('/usr/lib/libobjc.A.dylib','objc_|sel_|class_|object_|method_'),('/usr/lib/libSystem.B.dylib','')]
rest=set(syms)
for p,t in L:
    y=sorted(x for x in rest if re.match(t,x)); rest-=set(y)
    if not t: y+=['memcpy','memset','bzero','memmove','__chkstk_darwin']
    open(p.split('/')[-1]+'.tbd','w').write('--- !tapi-tbd-v3\narchs: [ arm64 ]\nplatform: ios\ninstall-name: %s\ncurrent-version: 1\ncompatibility-version: 1\nexports:\n  - archs: [ arm64 ]\n    symbols: [ %s ]\n...\n'%(p,', '.join(['_'+x for x in y]+(['dyld_stub_binder'] if not t else []))))
