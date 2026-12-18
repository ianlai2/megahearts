import numpy as np, pedalboard as pb
from pathlib import Path
def load(n):
 if n.startswith('kHs'): path=Path('C:/Program Files/Common Files/VST3/Kilohearts/'+n+'.vst3')
 else:path=Path('work/b/'+n+'_artefacts/Release/VST3/PW '+n+'.vst3')
 if path.is_dir():path=path/'Contents'/'x86_64-win'/path.name
 return pb.load_plugin(str(path.resolve()))
def probe(a):
 x=np.zeros((2,48000),np.float32);x[:,1000]=.25
 z=a(x,48000,buffer_size=512)[0]*4
 peak=np.argmax(abs(z))
 print('imp', peak-1000, np.round(np.sum(z*z),6), np.round(z[max(0,peak-2):peak+7],5),'len',np.sum(abs(z)>.0001))
 freq=abs(np.fft.rfft(z))
 print('Hz',np.round(freq[[0,30,60,110,220,440,880,1200,2000,4000,8000,16000,20000]],4))
def sine(a):
 y=np.stack([np.sin(np.arange(48000)*2*np.pi*500/48000).astype('f')]*2)
 for gain in [.05,.25,.5,1.,1.6]:
  o=a(y*gain,48000)[0,-24000:]
  print(gain, np.round(np.max(abs(o)),6),np.round(abs(np.fft.rfft(o))[250:2000:250]/12000,5))
if __name__=='__main__':
 for n in ('kHs Convolver','Imprint','kHs Shaper Table','Fold','kHs Filter Table','Prism'):
  print(n)
  try:a=load(n)
  except ImportError: print('scan fail');continue
  for k,v in a.parameters.items():
   vals=v.valid_values
   print(k,'=',getattr(a,k),vals if len(vals)<12 else [vals[0],vals[-1]])
  probe(a)
  if n in ('kHs Shaper Table','Fold'):sine(a)
  if n in ('kHs Filter Table','kHs Shaper Table'):
   for ix in [64,128,256]:
    a.frame=float(ix)
    print('frame',ix)
    probe(a)
    if n=='kHs Shaper Table':sine(a)


