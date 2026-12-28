#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PC test of geq.c: response against the ideal filters, noise, clicks, overload. Run it with run.py."""
import ctypes,sys,numpy as np
L=ctypes.CDLL(sys.argv[1] if len(sys.argv)>1 else './geq.so')
FS=48000;P=np.zeros(127,np.int16)
def setp(g=(0,0,0,0),f=(64,64,64,64),lt=0,lq=64,hq=64,ht=0):
  for b in range(4):P[101+b]=0x4000+round(g[b]*0x3f00/15);P[105+b]=f[b]<<8
  P[89]=lt<<8;P[90]=lq<<8;P[91]=hq<<8;P[92]=ht<<8
def go(x,en=1,hook=None):
  x=np.ascontiguousarray(x.astype(np.int32));
  for i in range(0,len(x)-31,32):
    if hook:hook(i//32)
    e=en if not callable(en) else en(i//32)
    L.geq(P.ctypes.data_as(ctypes.c_void_p),x[i:].ctypes.data_as(ctypes.c_void_p),e)
  return x
def st(m):return np.stack([m,m],1)
lo=[15,85,126,159];hi=[115,178,216,247]
def ideal(fr):
  w=np.ones_like(fr,complex)
  for b in range(4):
    v=P[105+b]/256;i=lo[b]+v*(hi[b]-lo[b])/127;g=np.tan(np.pi*20*1000**(i/255)/FS);db=(P[101+b]-0x4000)/0x3f00*15;A=10**(db/40)
    ty=P[89]>>8 if b==0 else P[92]>>8 if b==3 else 1
    k=2**.5;m=None
    if ty==2:m=(1,-k,-1)
    elif ty==1:
      Q=2**-.5 if 0 else (2**-(.5) if b in(0,3) else .5*2**(2.5847*(P[90 if b==1 else 91]/0x7f00)));k=1/(Q*A);m=(1,k*(A*A-1),0)
    elif b==0:g/=A**.5;m=(1,k*(A-1),A*A-1)
    else:g*=A**.5;m=(A*A,k*(1-A)*A,1-A*A)
    s=1j*np.tan(np.pi*fr/FS)/g;D=s*s+k*s+1
    w=w*(m[0]+m[1]*s/D+m[2]/D)
  return w
if __name__=='__main__':
  rng=np.random.default_rng(1);N=1<<17;fr=np.fft.rfftfreq(N,1/FS);sel=(fr>18)&(fr<21000);worst=0
  cases=[((15,0,0,0),(0,64,64,64),0,64,64,0),((-15,0,0,0),(127,64,64,64),0,64,64,0),((15,0,0,0),(0,)*4,1,0,0,0),((3,0,0,0),(0,)*4,2,0,0,0),((0,15,-15,0),(0,0,127,0),0,127,127,0),((0,-15,15,0),(0,127,0,0),0,0,0,0),((0,0,0,15),(0,0,0,127),0,0,0,0),((0,0,0,-15),(0,0,0,0),0,0,0,0),((0,0,0,15),(0,0,0,127),0,0,0,1),((6,-4,3,5),(40,64,64,64),0,64,64,0)]
  for c in cases:
    setp(*c);go(np.zeros((N,2)),0);go(np.zeros((N//2,2)))
    # exponential sweep impulse: measure by impulse at -12 dBFS
    x=np.zeros((N,2));a=.1 if any(c[0][1:]) else .9;x[0]=2**31*a;y=go(x)[:,0]/(2**31*a);H=np.fft.rfft(y);
    e=20*np.log10(abs(H[sel])/abs(ideal(fr[sel])));lvl=20*np.log10(abs(ideal(fr[sel])));ok=lvl>-40
    print(c,'worst error %.3f dB'%abs(e[ok]).max());worst=max(worst,abs(e[ok]).max())
  # noise: sine at -20 dBFS, residual after removing the fitted sine
  for c in (cases[0],cases[4],cases[9]):
    setp(*c);t=np.arange(N+48000);x=st(np.round(.1*2**31*np.sin(2*np.pi*1000*t/FS)));y=go(x)[48000:,0].astype(float);t=t[48000:]
    M=np.stack([np.sin(2*np.pi*1000*t/FS),np.cos(2*np.pi*1000*t/FS),np.ones(N)],1);co,*_=np.linalg.lstsq(M,y,rcond=None);r=y-M@co
    print('noise %.1f dBFS, DC %.1f dBFS'%(20*np.log10(r.std()/2**31+1e-12),20*np.log10(abs(co[2])/2**31+1e-12)))
  # flat and off are bit-exact
  setp();x=st(np.round(rng.normal(0,.2*2**31,48000)));go(np.zeros((48000,2)),0);assert (go(x.copy())==x).all();print('flat: bit-exact')
  setp((15,15,15,15));go(np.zeros((48000,2)),0);assert (go(x.copy(),0)==x).all();print('off: bit-exact')
  # clicks: 100 Hz sine; energy above 3 kHz when things change
  t=np.arange(96000);x=st(np.round(.1*2**31*np.sin(2*np.pi*100*t/FS)))
  def hf(y):
    y=y[:,0]/2**31;w=np.blackman(2049);w/=w.sum();
    import numpy as n;f=np.sinc(np.arange(-256,257)*2*3000/FS)*np.blackman(513);f/=f.sum();h=-f;h[256]+=1
    return 20*np.log10(abs(np.convolve(y,h,'valid')[4800:]).max()+1e-9)
  def knob(k):
    if k==1500:P[101]=0x7f00
  def ty(k):
    P[89]=0x200 if k>=1500 else 0
  def frq(k):
    P[106]=0x7f00 if k>=1500 else 0
  setp((9,0,0,0));print('steady %.0f dB'%hf(go(x.copy())))
  setp((9,0,0,0));print('off/on %.0f dB'%hf(go(x.copy(),lambda k:int(k<1000 or k>2000))))
  setp((-9,0,0,0));print('gain -9 to +15 at once %.0f dB'%hf(go(x.copy(),1,knob)))
  setp((9,0,0,0));print('shelf to high-pass %.0f dB'%hf(go(x.copy(),1,ty)))
  setp((0,12,0,0));print('LMF freq end to end %.0f dB'%hf(go(x.copy(),1,frq)))
  # overload: full-scale square into everything at +15, must stay clipped, not wrap
  for f0 in (30,116,200,1000,2500):
    setp((15,15,15,15),(64,64,64,64),1,127,127,1);t=np.arange(48000);sq=np.sign(np.sin(2*np.pi*f0*t/FS)+1e-9)*(2**31-64);y=go(st(sq))[24000:,0].astype(float);
    print('square %d Hz: peak %d, sign agreement %.3f'%(f0,abs(y).max(),(np.sign(y)==np.sign(sq[24000:])).mean()))
  assert worst<.1;print("response OK")
