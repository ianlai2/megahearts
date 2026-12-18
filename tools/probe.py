import numpy as np, pedalboard as pb
def load(n): return pb.load_plugin('C:/Program Files/Common Files/VST3/Kilohearts/'+n+'.vst3')
x=np.zeros((2,48000),np.float32);x[:,0]=.5
for n in ('Disperser','Faturator','kHs Convolver','Multipass'):
 a=load(n)
 for settings in ([{},dict(amount=1),dict(amount=0),dict(amount=1,frequency=1000,pinch=1)] if n=='Disperser' else [{},dict(width=0),dict(drive=0,fuzz=0)] if n=='Faturator' else [{}]):
  for k,v in settings.items():
   if k=='width':a.parameters[k].raw_value=0
   else:setattr(a,k,v)
  z=a(x,48000,buffer_size=512)
  print(n,settings, np.argmax(abs(z),1),np.sum(z*z,1),z[0,:8])
  if n=='Disperser':
   print(a.frequency, a.pinch)
  if n=='Faturator':
   y=np.stack([np.sin(np.arange(48000)*2*np.pi*500/48000).astype('f')]*2)
   for gain in [.1,.5]:
    o=a(y*gain,48000)
    print(gain,np.max(abs(o)),np.round(abs(np.fft.rfft(o[0,-24000:]))[250:2500:250]/12000,5))
