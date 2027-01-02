# recjob.py SERVICE : test copy of an Apple job, started through the recorder
import plistlib,sys
for s in sys.argv[1:]:
    p=plistlib.load(open('sys/m/root/System/Library/LaunchDaemons/%s.plist'%s,'rb')); a=p.get('ProgramArguments') or [p['Program']]
    p.pop('Program',None); p['ProgramArguments']=['/sbin/rec']+a; p['EnvironmentVariables']={**p.get('EnvironmentVariables',{}),'CFLOG_FORCE_STDERR':'1','OS_ACTIVITY_DT_MODE':'1'}; p['Label']='giza.'+s.split('.')[-1]; p.pop('LimitLoadFromHardware',None)
    plistlib.dump(p,open('jobs-big/%s.plist'%s,'wb'))
