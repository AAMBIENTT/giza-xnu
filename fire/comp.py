# what the panel shows: per-pixel alpha over black, like giza's display layer
import sys; from PIL import Image
d=open('fb.raw','rb').read(); im=Image.frombuffer('RGBA',(800,1280),d,'raw','RGBA',0,1)
bg=Image.new('RGBA',(800,1280),(0,0,0,255)); bg.alpha_composite(im); bg.convert('RGB').save(sys.argv[1])
