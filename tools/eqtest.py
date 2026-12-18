from tablecompare import *
N=48000
x=np.zeros((2,N),'f'); x[:,2048]=.25
def run(a,z=x,sr=48000):
 out=a(z,sr,buffer_size=512)
 assert np.isfinite(out).all()
 return out
def mag(a,z=x):
 return 20*np.log10(np.maximum(1e-10,abs(np.fft.rfft(run(a,z)*4))))
for vendor,dev in [('Carve EQ','Contour'),('Slice EQ','Vertex')]:
 b=pb.load_plugin('C:/Program Files/Common Files/VST3/Kilohearts/'+vendor+'.vst3')
 a=load(dev)
 print(vendor,len(b.parameters),dev,len(a.parameters))
 print(list(b.parameters)[-12:])
 print([k for k in a.parameters if k.startswith('master')])
 for u in [b,a]:
  for sr in [44100,48000,96000]:
   out=run(u,x,sr); print('flat',u.name,sr,'err',np.max(abs(out-x)), 'peak',np.argmax(abs(out[0]))-2048,'mag',np.round(abs(np.fft.rfft(out[0]*4))[[20,1000,12000,20000]],6))
  if u is b:
   if 'gain' in u.parameters:
    u.parameters['gain'].raw_value=.65
    print('vendor gain',u.gain, mag(u)[0,1000])
 if dev=='Contour':
  a.a_3_1000_hz_db=6.
 else:
  a.band_1_frequency_hz=1000.; a.band_1_gain_db=6.; a.band_1_channel='A'
 print('stereo linked', mag(a)[:,[50,500,800,1000,1250,2000,12000]].round(4))
 a.master_mode='Left / Right'
 print('LR',mag(a)[:,1000].round(6))
 a.master_mode='Mid / Side'
 print('MS mid',mag(a)[:,1000].round(6), 'side',mag(a,x*np.array([[1],[-1]],'f'))[:,1000].round(6))
 a.master_mode='Linked'
 if dev=='Vertex':
  a.band_1_shape='Off'; a.band_32_shape='Peak'; a.band_32_frequency_hz=1000.; a.band_32_gain_db=6.; a.master_offset_st=12.
  print('band32 octave',np.argmax(mag(a)[0]),mag(a)[0,2000])
  a.master_offset_st=0.;a.band_32_shape='High cut'
  for slope in a.parameters['band_32_slope'].valid_values:
   a.band_32_slope=slope
   print(slope,mag(a)[0,[1000,2000,4000]].round(2))
  a.band_32_shape='Off'; a.master_oversample='Off'
  print('bypass Vertex no up',np.max(abs(run(a)-x)))
 else:
  a.master_depth=-100.;print('depth invert',mag(a)[:,1000])
  a.master_depth=0.;print('depth 0',np.max(abs(run(a)-x)))
  a.master_depth=100.; a.a_3_1000_hz_db=0.
  for hz in (20,1000,8000,16000,20000):
   k=next(k for k in a.parameters if k.startswith('a_') and k.endswith('_'+str(hz)+'_hz_db'))
   setattr(a,k,6.)
   print(k,mag(a)[0,hz])
   setattr(a,k,0.)
 b=pb.load_plugin('C:/Program Files/Common Files/VST3/Kilohearts/'+vendor+'.vst3')
 a=load(dev)
 a.master_output_db=9.
 print('gain +9',mag(a)[0,1000])
 a.master_output_db=0.
 a.master_mode='Left / Right'
 if dev=='Contour':
  a.b_3_1000_hz_db=-6.
 else:
  a.band_1_channel='B';a.band_1_frequency_hz=1000.;a.band_1_gain_db=-6.
 print('LR B',mag(a)[:,1000])
 a.master_mode='Mid / Side'
 print('MS B',mag(a)[:,1000],mag(a,x*np.array([[1],[-1]],'f'))[:,1000])
 if dev=='Vertex':
  a.master_mode='Linked'
  for shape in a.parameters['band_1_shape'].valid_values:
   a.band_1_shape=shape
   print(shape,mag(a)[0,[100,1000,10000]].round(3))
