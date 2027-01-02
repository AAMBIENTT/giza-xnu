# sheet.py [N]: contact sheet of the last N pictures -> /tmp/sheet.png
import glob,sys
from PIL import Image,ImageDraw
f=sorted(glob.glob('/tmp/shots/*.png'))[-int(sys.argv[1]) if len(sys.argv)>1 else -10:]; W=5; s=Image.new('RGB',(W*330,((len(f)+W-1)//W)*530),'gray'); d=ImageDraw.Draw(s)
for i,p in enumerate(f): s.paste(Image.open(p).resize((320,512)),((i%W)*330,(i//W)*530+14)); d.text(((i%W)*330+4,(i//W)*530),p.split('/')[-1][:-4]+'s',fill='white')
s.save('/tmp/sheet.png'); print(len(glob.glob('/tmp/shots/*.png')),[p.split('/')[-1][:-4] for p in f])
