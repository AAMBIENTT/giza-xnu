# fns.py LISTING REGEX : functions whose strings/calls match, with their strings
import re,sys
for b in open(sys.argv[1]).read().split('\n==== ')[1:]:
    c=re.findall(r"   ; (.*)",b)
    if re.search(sys.argv[2],' '.join(c)): print('==',b.split('\n')[0],'|',' | '.join(x for x in c if not re.match(r'_objc_|0x|_(CF)?[Rr]elease|___stack',x))[:1500])
