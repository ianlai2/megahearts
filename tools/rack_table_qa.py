import numpy as np, pedalboard as pb,os
def load(n):
 if n in ('Relay','Divide','Prism','Fold','Imprint'):
  return pb.load_plugin(os.path.abspath(f'work/b/{n}_artefacts/Release/VST3/PW {n}.vst3/Contents/x86_64-win/PW {n}.vst3'))
 return pb.load_plugin('C:/Program Files/Common Files/VST3/Kilohearts/'+n+'.vst3')
sr=48000
x=np.zeros((2,sr),np.float32);x[:,8192]=[.8,.3]

x=np.zeros((2,48000),np.float32);x[:,1024]=[1.,1.]
d=load('Divide')
m=load('Multipass')
for j in [0,2,3,4]:
 if j:
  m.parameters[f'lane_{j}_solo'].raw_value=1.
  d.parameters[f'mixer_{1+j//2}_band_{j}_mode'].raw_value=1.
 z=m(x,48000,buffer_size=512)
 y=d(x,48000,buffer_size=512)
 print('Divide',j,np.max(abs(y-z)),np.argmax(abs(y[0]))-1024,flush=True)
 if j:
  m.parameters[f'lane_{j}_solo'].raw_value=0.
  d.parameters[f'mixer_{1+j//2}_band_{j}_mode'].raw_value=1./3.
s=load('Snap Heap')
r=load('Relay')
x=np.zeros((2,48000),np.float32);x[:,8192]=[.8,.3]
print("Relay neutral",np.max(abs(r(x,sr)-s(x,sr))))
print("Relay 1 gain",r.parameters['mixer_1_lane_1_gain_db'])
for j in [1,2,3,4]:
 default=s.parameters[f'lane_{j}_gain'].raw_value
 err=0
 for v in np.linspace(0.,1.,9):
  s.parameters[f'lane_{j}_pan'].raw_value=float(v)
  r.parameters[f'mixer_{1+(j-1)//2}_lane_{j}_pan'].raw_value=float(v)
  a=s(x,48000,buffer_size=512)
  b=r(x,48000,buffer_size=512)
  err=max(err,np.max(abs(a-b)))
 s.parameters[f'lane_{j}_pan'].raw_value=.5
 r.parameters[f'mixer_{1+(j-1)//2}_lane_{j}_pan'].raw_value=.5
 print('Relay pan',j,err)
 for v in [0.,1.]:
  s.parameters[f'lane_{j}_gain'].raw_value=v
  r.parameters[f'mixer_{1+(j-1)//2}_lane_{j}_gain_db'].raw_value=v
  a=s(x,48000,buffer_size=512)
  b=r(x,48000,buffer_size=512)
  print('Relay gain',j,v,np.max(abs(a-b)))
 s.parameters[f'lane_{j}_gain'].raw_value=default
 r.parameters[f'mixer_{1+(j-1)//2}_lane_{j}_gain_db'].raw_value=.9
r=load('Relay')
r.parameters['mixer_1_lane_1_pan'].raw_value=1.
r.parameters['mixer_1_lane_2_pan'].raw_value=0.
print('Relay serial',r(x,sr)[:,8192])
r.parameters['routing_1_into_2'].raw_value=1.
print('Relay parallel',r(x,sr)[:,8192])

for n in ['Prism','Fold','Imprint']:
 print(n,flush=True)
 a=load(n)
 key=[k for k in a.parameters if k.endswith('_mix')][0]
 rng=np.random.default_rng(168)
 x=np.zeros((2,32768),np.float32); x[:,8192]=[.5,.1]
 z=rng.uniform(-.25,.25,size=x.shape).astype('f');z[:,:8192]=0
 for sr in [44100,48000,96000,192000]:
  a.parameters[key].raw_value=0
  dry=a(z,sr,buffer_size=127)
  a.parameters[key].raw_value=1
  wet=a(z,sr,buffer_size=127)
  wet2=a(z,sr,buffer_size=2048)
  imp=a(x,sr,buffer_size=64)
  a.parameters[key].raw_value=.5
  mid=a(z,sr,buffer_size=127)
  print('sr',sr,'latency',a.reported_latency_samples,'dry',np.max(abs(dry-z)),'wet variation blocks',np.max(abs(wet-wet2)),'wet pk shift',np.argmax(abs(imp[0]))-8192,'mix err',np.max(abs(mid-(z+wet)*.5)),'wet peak',np.max(abs(wet)),flush=True)
 a.parameters[key].raw_value=1
 if n=='Imprint':
  for src in [0,.25,.5,.75,1]:
   a.parameters['impulse_source'].raw_value=src
   y=a(x,48000,buffer_size=256)
   print('source',src,'response',np.linalg.norm(y[0]),np.argmax(abs(y[0]))-8192,y[0,8192])
  a.parameters['impulse_source'].raw_value=0
  a.parameters['space_delay_time_ms'].raw_value=(.05)**.25
  y=a(x,48000,buffer_size=256)
  print('100 ms delay shift',np.argmax(abs(y[0]))-8192)
  a.parameters['space_sync_mode'].raw_value=1
  a.parameters['space_delay_steps'].raw_value=1./64
  for i in range(7):
   a.parameters['space_division'].raw_value=i/6
   y=a(x,48000,buffer_size=257)
   print('sync step',i,np.argmax(abs(y[0]))-8192)
 else:
  opts=['spectrum_phase','spectrum_table'] if n=='Prism' else ['transfer_loop_mode','transfer_table']
  if n=='Fold': a.parameters['transfer_drive_db'].raw_value=1.
  for opt in opts:
   for v in [0,.333333,.666666,1]:
    a.parameters[opt].raw_value=v
    y=a(z,48000,buffer_size=127)
    imp=a(x,48000,buffer_size=127)
    print(opt,v,'energy',np.linalg.norm(y[0]),'peak shift',np.argmax(abs(imp[0]))-8192)
   a.parameters[opt].raw_value=0
 peak=0
 for j in range(64):
  for k,p in a.parameters.items():
   if k!='bypass':p.raw_value=float(rng.choice([0.,1.,rng.random()]))
  y=a(z,[44100,48000,96000,192000][j%4],buffer_size=[31,64,257,1024,2048][j%5])
  assert np.all(np.isfinite(y))
  peak=max(peak,np.max(abs(y)))
 print('random peak',peak,flush=True)
