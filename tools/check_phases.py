import os,sys
import numpy as np
sys.path.insert(0,os.path.abspath('work/pylib'))
from pedalboard import load_plugin
def effect(name):
 f=f'work/b/{name}_artefacts/Release/VST3/PW {name}.vst3/Contents/x86_64-win/PW {name}.vst3'
 return load_plugin(os.path.abspath(f))
def ref(name):
 return load_plugin('C:/Program Files/Common Files/VST3/Kilohearts/'+name+'.vst3')
def compare(x,y):
 return np.round([np.linalg.norm(x-y)/max(1.e-9,np.linalg.norm(x)),np.linalg.norm(y)/max(1.e-9,np.linalg.norm(x)),np.max(abs(x-y)),np.max(abs(x)),np.max(abs(y))],7)
def inp(rate):
 t=np.arange(rate)
 x=np.zeros((2,rate),dtype=np.float32); x[:,rate//4]=.5
 y=np.tile((.5*np.sin(t*500*2*np.pi/rate)).astype('f'),(2,1))
 return x,y
if sys.argv[1]=='d':
 a,b=ref("Disperser"),effect("Drift")
 print(b.parameters)
 for rate in [48000,44100,96000]:
  x,_=inp(rate)
  for amount,freq,q in [(16,130,.5),(0,130,.5),(1,130,.5),(1,1000,1),(16,1000,1),(32,5000,5),(4,12000,10)]:
   a.amount=amount;a.parameters['frequency'].raw_value=np.log(freq/20)/np.log(1000);a.parameters['pinch'].raw_value=((q-.5)/15.5)**.25
   b.phase_amount=amount;b.parameters['phase_frequency_hz'].raw_value=np.log(freq/20)/np.log(1000);b.parameters['phase_pinch'].raw_value=((q-.5)/15.5)**.25
   u=a(x,rate,buffer_size=256);v=b(x,rate,buffer_size=256)
   print((rate,amount,freq,q),a.frequency,b.phase_frequency_hz,a.pinch,b.phase_pinch,compare(u,v),np.argmax(abs(u[0]))-np.argmax(abs(v[0])),u[0,rate//4:rate//4+2],v[0,rate//4:rate//4+2])
else:
 a,b=ref("Faturator"),effect("Ember")
 print(b.parameters)
 for rate in [48000,44100]:
  x,y=inp(rate)
  for dr,fu,w,c,m in [(52,27,0,50,100),(0,0,0,50,100),(100,0,0,50,100),(0,100,0,50,100),(52,27,-100,50,100),(52,27,50,50,100),(52,27,100,50,100),(52,27,0,500,100),(52,27,0,50,0)]:
   a.drive=dr;a.fuzz=fu;a.parameters['width'].raw_value=(w+100)/200;a.parameters["color"].raw_value=np.sqrt((c-50)/1950);a.mix=m
   b.saturation_drive=dr;b.saturation_fuzz=fu;b.saturation_width=w;b.parameters["saturation_color_hz"].raw_value=np.log(c/50)/np.log(40);b.saturation_mix=m
   u=a(x,rate,buffer_size=256);v=b(x,rate,buffer_size=256)
   print((rate,dr,fu,w,c,m),a.width,compare(u,v),np.argmax(abs(u),axis=1)-rate//4,np.argmax(abs(v),axis=1)-rate//4,u[0,rate//4:rate//4+2],v[0,rate//4:rate//4+2])
   u=a(y,rate,buffer_size=256)[:,rate//2:];v=b(y,rate,buffer_size=256)[:,rate//2:]
   print("tone",compare(u,v), np.round(abs(np.fft.rfft(u[0]))[250:1600:250]*4/rate,4),np.round(abs(np.fft.rfft(v[0]))[250:1600:250]*4/rate,4))




