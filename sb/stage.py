# stage.py: copy the part of iPadOS that the home screen can use into st/ (local only)
import os,re,shutil
R='/home/claude/giza/sys/m/root'; O='/home/claude/giza/st'
T='System/Library bin sbin usr Applications Library'.split()
X=re.compile(r'^(System/Library/(Caches|LinguisticData|PreinstalledAssets|Speech|TTSPlugins|ProductDocuments|DataClassMigrators|Messages/|OnBoardingBundles|ScreenReader|Kernels|LaunchDaemons/|Audio/(Tunings|UISounds/Modern)|VoiceServices|MediaCapture|Firmware)|usr/(standalone|share/(tokenizer|firmware|langid|man)|libexec/(locationd|lskd))|Library/(Audio|Ringtones|MusicUISupport)|Applications/(AppStore|Setup|FunCamera|iMessage|Feedback|Animoji))')
Y=re.compile(r'\.(weights|ktx|mp4|mov|m4v|metallib|dat|ir|msgpack|bbfw|espresso|m4a|caf|m4r|bnns|shape|net)$|\.mlmodelc/|/(?!en|English|Base)[A-Za-z_\-]+[A-Za-z0-9_\-]*\.lproj(/|$)|Vision\.framework/|VideoProcessing\.framework/|HomeAI|iWorkImport|SetupAssistantUI\.framework/Assets|CoreRE\.framework|RealityKit|ARKit|AppleCV3D|RawCamera|Espresso\.framework|/sys\.dic$')
K=re.compile(r'icudt|CoreGlyphs|apple-logo'); n=b=0
def put(rel):
    global n,b
    s=R+'/'+rel; t=O+'/'+rel
    if not K.search(rel) and (X.search(rel) or Y.search(rel)): return
    if os.path.islink(s): os.makedirs(os.path.dirname(t),exist_ok=True); os.symlink(os.readlink(s),t); return
    os.makedirs(os.path.dirname(t),exist_ok=True); shutil.copyfile(s,t); os.chmod(t,os.lstat(s).st_mode&0o7777); n+=1; b+=os.path.getsize(t)
for top in T:
    for d,ds,fs in os.walk(R+'/'+top):
        rel=d[len(R)+1:]
        ds[:]=[x for x in ds if not X.search(rel+'/'+x+'/') and not Y.search(rel+'/'+x+'/')] if not K.search(rel) else ds
        for f in fs+[x for x in ds if os.path.islink(d+'/'+x)]: put(rel+'/'+f)
print(n,'files',b>>20,'MB')
