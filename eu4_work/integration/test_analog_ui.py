"""A1 / exp9 Analog oscillators, UI core (M4): a Type per Wavetable oscillator
(no instrument menu entry since exp9), persistence incl. pre-exp9 projects,
page controls and the drawn waveform. Model reads/writes and event posting are
fixtures."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N # 1.6.8 port: version-dependent native offsets
import struct,unittest,gc
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import *
from test_integration import Fixture,UU,IMAGE
KNOBS=0x24043500;TRACK=0x91;VIEW=0x20030000;EV=0x20031000
TYPE1,TYPE2=N.NKEY(0xbf),N.NKEY(0xdd)
def wave(shape,q):
 # Python twin of analog_wave_value (exp9 map, integer C semantics).
 cdiv=lambda a,b:int(a/b)
 x=q&1023;s=min(shape,255);saw=x*2-1024;u=512-x if x<512 else x-512
 tri=1024-u*4;sine=1024-cdiv(u*u,64) if u<256 else cdiv((512-u)*(512-u),64)-1024
 if s<=4:return sine
 if s<44:return sine+cdiv((tri-sine)*(s-4),40)
 if s<=52:return tri
 if s<90:return tri+cdiv((saw-tri)*(s-52),38)
 if s<=96:return saw
 blend=256 if s>=176 else cdiv((s-96)*16,5);width=512-(cdiv((s-176)*5418,1000) if s>176 else 0)
 pulse=1024 if x<width else -1024;return cdiv(saw*(256-blend)+pulse*blend,256)
KEEP=[]
class UI(Fixture):
 def __init__(self):
  super().__init__();KEEP.append(self);self.posted=[];self.native_calls=[];self.type=18
  self.u.hook_add(UC_HOOK_CODE,self.model)
 def model(self,u,a,n,d):
  r=[u.reg_read(x) for x in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)]
  if a==0x0816fc34:self.posted.append(struct.unpack('<5I',u.mem_read(r[1],20)));self.ret()
  elif a==0x08133614:self.w(r[3],3);self.ret(1)
  elif a==0x08133cfc:self.w(r[1],TRACK);self.ret(1)
  elif a==0x08133f7c:self.ret(self.type)
  elif a==0x0814ecd4:self.native_calls.append(struct.unpack('<H',u.mem_read(r[1],2))[0]);self.ret(0)
 def menu(self,code):
  # exp9: 0x1052 (the retired "Virtual Analog" menu action) now means: both oscillators' Type -> Analog.
  if code==0x1052:return self.types(3)
  self.u.mem_write(EV,struct.pack('<5I',code,0,0,0,0));return self.call(UU['analog_menu_event'],VIEW,EV)
 def cf(self,key,value):self.u.mem_write(EV,struct.pack('<4I',0xcf,TRACK,key,value));return self.call(UU['analog_model_event'],0x30024b00,EV)
 def types(self,mask):
  for i,key in enumerate((TYPE1,TYPE2)):self.cf(key,mask>>i&1)
 def entry(self):
  for i in range(128):
   e=KNOBS+32+i*16
   if self.r(e) and self.r(e+4)==TRACK:return e
 def analog(self,handle=TRACK):return self.call(UU['analog_track'],handle)
 def sync(self):
  for i in range(128):
   e=KNOBS+32+i*16
   if self.r(e) and self.r(e+4)==TRACK:return self.u.mem_read(e+8,1)[0]
class Tests(unittest.TestCase):
 def test_batched_waveform_is_pixel_identical_and_square_uses_fewer_fills(self):
  p=UI();p.menu(0x1052);view=0xc0040000;pane=view+0x3550;ctx=0x20033000
  p.w(view,0x0819e894);p.w(pane+0x2c,view);p.w(ctx,1);p.w(ctx+4,0x20035000)
  fills=[]
  def trace(u,a,n,d):
   if a==0x08182314:p.ret()
   elif a==0x08140ebc:p.ret(0xf6)
   elif a==0x08166ef6:
    fills.append((struct.unpack('<4i',u.mem_read(u.reg_read(UC_ARM_REG_R0),16)),u.reg_read(UC_ARM_REG_R1)));p.ret()
  callback=p.u.hook_add(UC_HOOK_CODE,trace)
  def raster(rectangles,width,height):
   pixels=bytearray((width+1)*(height+2))
   for (x,y,w,h),colour in rectangles:
    for row in range(y,y+h):
     start=row*(width+1)+x;pixels[start:start+w]=bytes([colour])*w
   return pixels
  for width,height in ((80,32),(159,64),(320,100)):
   for off,value in ((4,0),(8,0),(12,width),(16,height)):p.w(pane+off,value)
   span=width-24;cy=height//2;amp=height*3//8
   for shape in range(256):
    fills.clear();p.u.mem_write(0x24043d34,bytes([shape]))
    p.call(UU['analog_wave_paint'],pane,ctx)
    expected=[((0,0,width,height),0xf1),((12,cy,span,1),0xf3)];prev=0
    for i in range(span):
     v=wave(shape,(i*2048//span)&1023)
     yy=cy+int(v*amp/1024);top=min(prev,yy) if i else yy;bot=max(prev,yy) if i else yy
     expected.append(((12+i,top,2,bot-top+2),0xf6));prev=yy
    with self.subTest(width=width,height=height,shape=shape):
     self.assertEqual(raster(fills,width,height),raster(expected,width,height))
     if shape==176:self.assertLess(len(fills),len(expected)//4)
  p.u.hook_del(callback)

 def test_instrument_menu_is_native_again(self):
  # exp9: no "Virtual Analog" cell; the native menu shows its eight cells.
  cell=0x081981f8+8*20;code,label,_,_,_=struct.unpack('<5I',IMAGE[cell-0x08040000:cell-0x08040000+20])
  self.assertEqual(code,0);self.assertEqual(IMAGE[0x08141370-0x08040000:0x08141372-0x08040000],bytes.fromhex('0823')) # movs r3,#8
  p=UI();p.u.mem_write(EV,struct.pack('<5I',0x1052,0,0,0,0));p.call(UU['analog_menu_event'],VIEW,EV)
  self.assertEqual(p.native_calls,[0x1052]);self.assertEqual(p.posted,[]);self.assertIsNone(p.entry())
 def test_type_per_oscillator(self):
  p=UI();p.registry();out=0x20031300;p.call(UU['analog_registry'])
  for key in (TYPE1,TYPE2):
   d=p.r(0x30031484)+key*32;self.assertEqual(struct.unpack('<HB',p.u.mem_read(d,3)),(key,7))
   self.assertEqual(p.text(p.r(d+4)),'Type');self.assertEqual(p.r(d+12),2)
   self.assertEqual([p.text(p.r(p.r(d+8)+4*i)) for i in range(2)],['Wavetable','Analog'])
  self.assertIsNone(p.entry());self.assertEqual(p.cf(TYPE1,1),1)
  self.assertEqual(p.u.mem_read(p.entry()+8,8),bytes([0,0,2,0,0,0,0,13])) # OSC2 stays Wavetable
  self.assertEqual(p.analog(),0) # "Virtual Analog" only with both
  p.call(UU['analog_get'],TYPE1,out);self.assertEqual(p.r(out),1);p.call(UU['analog_get'],TYPE2,out);self.assertEqual(p.r(out),0)
  p.cf(TYPE2,1);self.assertEqual(p.u.mem_read(p.entry()+10,1),b'\0');self.assertEqual(p.analog(),1)
  p.cf(TYPE1,0);self.assertEqual(p.u.mem_read(p.entry()+10,1),b'\1');self.assertEqual(p.analog(),0)
  p.cf(TYPE2,0);self.assertEqual(p.u.mem_read(p.entry()+10,1),b'\3') # Glide / Sync kept, both Wavetable
  p.call(UU['analog_get'],TYPE2,out);self.assertEqual(p.r(out),0)
 def test_choosing_plain_wavetable_clears_analog(self):
  p=UI();p.menu(0x1052);p.menu(N.NUI(0x102a));self.assertEqual(p.native_calls,[N.NUI(0x102a)]);self.assertEqual(p.analog(),0)
 def test_other_menu_actions_stay_native(self):
  p=UI();p.menu(0x1052);p.menu(N.NUI(0x1024));self.assertEqual(p.native_calls,[N.NUI(0x1024)]);self.assertEqual(p.analog(),1)
 def test_not_a_wavetable_track_is_not_marked(self):
  p=UI();p.type=14;p.menu(0x1052);self.assertEqual(p.analog(),0);self.assertIsNone(p.entry())
 def test_saved_and_loaded_with_the_track(self):
  p=UI();p.menu(0x1052);obj=0x20031200;p.u.mem_write(obj+4,b'\x12');p.w(obj+0x10,TRACK)
  p.call(UU['kick_ui_save'],obj,0x20017000);self.assertEqual(p.attrs['bento_analog'],1);self.assertEqual(p.attrs['bento_analog_sync'],0)
  p.menu(N.NUI(0x102a));self.assertEqual(p.analog(),0)
  p.call(UU['kick_ui_load'],0x20017100,obj);self.assertEqual(p.analog(),1);self.assertEqual(p.sync(),0)
  p.attrs['bento_analog_sync']=1;p.call(UU['kick_ui_load'],0x20017100,obj);self.assertEqual(p.sync(),1)
  self.assertEqual(p.attrs['bento_analog_osc'],3)
  p.attrs['bento_analog_osc']=1;p.call(UU['kick_ui_load'],0x20017100,obj);self.assertEqual(p.u.mem_read(p.entry()+10,1),b'\2')
  p.attrs['bento_analog']=0;p.call(UU['kick_ui_load'],0x20017100,obj);self.assertEqual(p.analog(),0)
 def test_pre_exp9_virtual_analog_project_loads_with_both_oscillators_analog(self):
  p=UI();obj=0x20031200;p.u.mem_write(obj+4,b'\x12');p.w(obj+0x10,TRACK)
  p.attrs.update({'bento_analog':1,'bento_analog_sync':1,'bento_analog_glide':30}) # an A1 / exp8 track: no bento_analog_osc
  p.call(UU['kick_ui_load'],0x20017100,obj);self.assertEqual(p.analog(),1)
  self.assertEqual(p.u.mem_read(p.entry()+8,3),bytes([1,30,0]))
  p.call(UU['kick_ui_save'],obj,0x20017000);self.assertEqual(p.attrs['bento_analog_osc'],3)
 def test_plain_wavetable_saves_nothing(self):
  p=UI();obj=0x20031200;p.u.mem_write(obj+4,b'\x12');p.w(obj+0x10,TRACK)
  p.call(UU['kick_ui_save'],obj,0x20017000);self.assertNotIn('bento_analog',p.attrs)
 def test_sync_is_private(self):
  p=UI();p.registry();p.menu(0x1052);out=0x20031300
  p.call(UU['analog_get'],N.NKEY(0x1d1),out);self.assertEqual(p.r(out),0)
  d=p.r(0x30031484)+N.NKEY(0x1d1)*32;self.assertEqual(struct.unpack('<H',p.u.mem_read(d,2))[0],N.NKEY(0x1d1));self.assertEqual(p.text(p.r(d+4)),'Sync');self.assertEqual((p.r(d+16),p.r(d+20)),(0,1))
  p.u.mem_write(EV,struct.pack('<4I',0xcf,TRACK,N.NKEY(0x1d1),1));self.assertEqual(p.call(UU['analog_model_event'],0x30024b00,EV),1)
  self.assertEqual(p.sync(),1);p.call(UU['analog_get'],N.NKEY(0x1d1),out);self.assertEqual(p.r(out),1)
  p.u.mem_write(EV,struct.pack('<4I',0xcf,TRACK,N.NKEY(0x1d1),0));p.call(UU['analog_model_event'],0x30024b00,EV);self.assertEqual(p.sync(),0)
  p.u.mem_write(EV,struct.pack('<4I',0xcf,TRACK,2,5));self.assertEqual(p.call(UU['analog_model_event'],0x30024b00,EV),0) # other keys stay native
 def test_sync_on_a_plain_wavetable_does_nothing(self):
  p=UI();p.u.mem_write(EV,struct.pack('<4I',0xcf,TRACK,N.NKEY(0x1d1),1));p.call(UU['analog_model_event'],0x30024b00,EV);self.assertEqual(p.analog(),0)
 def keys(self,p,wavetable=1):
  src=0x0819e918;dst=0x20032000;p.call(UU['analog_page_keys'],dst,src,0xb0,wavetable)
  return list(struct.unpack('<88H',p.u.mem_read(dst,0xb0)))
 def test_wavetable_page_gets_type_glide_sync_and_position_name(self):
  p=UI();p.registry();native=list(struct.unpack_from('<88H',IMAGE,0x0819e918-0x08040000))
  self.assertEqual(native[:16],[0xc4,3,0xc9,0,0,0,0,0,0xc4,3,0xc9,0,0,0,0,0])
  pos=p.r(0x30031484)+0xc9*32
  k=self.keys(p) # a plain Wavetable track: Type on both rows, Glide / Sync fifth
  self.assertEqual(k[:8],[0xc4,3,0xc9,TYPE1,N.NKEY(0x142),0,0,0]);self.assertEqual(k[8:16],[0xc4,3,0xc9,TYPE2,N.NKEY(0x1d1),0,0,0]);self.assertEqual(k[16:],native[16:])
  self.assertEqual(p.text(p.r(pos+4)),'Position')
  p.cf(TYPE1,1);self.assertEqual(p.text(p.r(pos+4)),'Wave/Pos') # mixed
  p.cf(TYPE2,1);self.assertEqual(p.text(p.r(pos+4)),'Waveform');self.assertEqual(self.keys(p),k)
  p.menu(N.NUI(0x102a));self.keys(p);self.assertEqual(p.text(p.r(pos+4)),'Position') # plain Wavetable again
  p.menu(0x1052);self.keys(p);self.assertEqual(self.keys(p,0),native);self.assertEqual(p.text(p.r(pos+4)),'Position') # Granular page
 def test_glide_is_private_and_scaled(self):
  p=UI();p.registry();p.menu(0x1052);out=0x20031300
  p.u.mem_write(EV,struct.pack('<4I',0xcf,TRACK,N.NKEY(0x142),455));self.assertEqual(p.call(UU['analog_model_event'],0x30024b00,EV),1)
  p.call(UU['analog_get'],N.NKEY(0x142),out);self.assertEqual(p.r(out),460)
  e=[KNOBS+32+i*16 for i in range(128) if p.r(KNOBS+32+i*16+4)==TRACK][0];self.assertEqual(p.u.mem_read(e+9,1)[0],46)
  d=p.r(0x30031484)+N.NKEY(0x142)*32;self.assertEqual(p.text(p.r(d+4)),'Glide')
  obj=0x20031200;p.u.mem_write(obj+4,b'\x12');p.w(obj+0x10,TRACK);p.call(UU['kick_ui_save'],obj,0x20017000);self.assertEqual(p.attrs['bento_analog_glide'],46)
  p.menu(N.NUI(0x102a));p.call(UU['kick_ui_load'],0x20017100,obj);self.assertEqual(p.u.mem_read(e+9,1)[0],46)
 def test_wave_pane_hooks_and_shape(self):
  # P4: the wave pane class tick/paint go through our functions.
  for slot,fn in [(0x081b3a18,'analog_wave_tick'),(0x081b3a1c,'analog_wave_paint')]:
   self.assertEqual(struct.unpack_from('<I',IMAGE,slot-0x08040000)[0],UU[fn]|1)
  p=UI();v=lambda s,q:struct.unpack('<i',struct.pack('<I',p.call(UU['analog_wave_value'],s,q)))[0]
  self.assertEqual([v(0,q) for q in (0,256,512)],[-1024,0,1024]) # sine (-cos): low at the start, peak mid-cycle
  self.assertEqual([v(48,q) for q in (0,256,512,768)],[-1024,0,1024,0]) # triangle
  self.assertEqual([v(96,q) for q in (0,512,1023)],[-1024,0,1022]) # saw
  self.assertEqual([v(176,q) for q in (0,511,512,1023)],[1024,1024,-1024,-1024]) # square
  self.assertEqual([v(255,q) for q in (0,80,90,512)],[1024,1024,-1024,-1024]) # 8% pulse
 def test_waveform_tracks_base_shape_not_audio_modulation(self):
  p=UI();p.menu(0x1052);view=0xc0040000;flags=0x20033000
  p.w(view,0x0819e894)
  for idx,offset in enumerate((0x3550,N.SYNTH_KNOB2)):
   pane=view+offset;p.w(pane+0x2c,view);p.w(view+N.SYNTH_VALUES+idx*4,40+idx)
   p.w(0x3001fe2c,1000)
   p.call(UU['analog_wave_tick'],pane,flags)
   self.assertEqual(p.u.mem_read(0x24043d34+idx,1),bytes([40+idx]))
   p.u.mem_write(0x24043d36,b'\0')
   # Publish different sounding shapes/counters; base values must still win.
   p.w(0x240434f8,TRACK);p.w(0x240434fc,0x1234ffff)
   p.w(0x3001fe2c,1100)
   p.call(UU['analog_wave_tick'],pane,flags)
   self.assertEqual(p.u.mem_read(0x24043d34+idx,1),bytes([40+idx]))
   self.assertEqual(p.u.mem_read(0x24043d36,1)[0]&(1<<idx),0)
   p.w(view+N.SYNTH_VALUES+idx*4,120+idx);p.w(0x3001fe2c,1200)
   p.call(UU['analog_wave_tick'],pane,flags)
   self.assertEqual(p.u.mem_read(0x24043d34+idx,1),bytes([120+idx]))
 def test_loaded_wavetable_label_stays_hidden_after_leaving_analog(self):
  p=UI();p.menu(0x1052);view=0xc0040000;pane=view+0x3550;flags=0x20033000
  p.w(view,0x0819e894);p.w(pane+0x2c,view)
  p.call(UU['analog_wave_tick'],pane,flags)
  self.assertEqual(p.u.mem_read(pane+N.WAVE(0x134),1),b'\1')
  p.menu(N.NUI(0x102a))
  handle=0x20033100;p.w(handle,500)
  p.call(0x08182770,pane,handle) # native loaded-WAV binding hides No WAV
  self.assertEqual(p.u.mem_read(pane+N.WAVE(0x134),1),b'\1')
  p.call(UU['analog_wave_tick'],pane,flags)
  self.assertEqual(p.u.mem_read(pane+N.WAVE(0x134),1),b'\1')
  self.assertEqual(p.r(pane+0x34),500)
 def test_label_flag_set_by_the_tick_is_the_field_the_native_binding_clears(self):
  # 1.6.8 port: the pane's label-hidden byte moved (+134 -> +29C). The oracle is native code, not a
  # shared number: the native WAV binding with an empty handle clears the hidden flag of its label,
  # so it must clear exactly the byte our tick set, and our tick must have written nothing else
  # between the header (+38) and the end of the pane.
  p=UI();p.menu(0x1052);view=0xc0040000;pane=view+0x3550;flags=0x20033000;size=N.SYNTH_KNOB2-0x3550
  p.w(view,0x0819e894);p.w(pane+0x2c,view)
  before=bytes(p.u.mem_read(pane+0x38,size-0x38))
  p.call(UU['analog_wave_tick'],pane,flags)
  after=bytes(p.u.mem_read(pane+0x38,size-0x38))
  changed=[0x38+i for i in range(len(before)) if before[i]!=after[i]]
  self.assertEqual(changed,sorted({N.WAVE(0x134),N.WAVE(0x174)}))
  handle=0x20033100;p.w(handle,0)
  p.call(0x08182770,pane,handle)
  self.assertEqual(p.u.mem_read(pane+N.WAVE(0x134),1),b'\0')
 def test_native_no_wav_text_resolves_track_without_waiting_for_key_copy(self):
  p=UI();seen=[]
  def setter(u,a,n,d):seen.append(p.text(u.reg_read(UC_ARM_REG_R1)));p.ret()
  hook=p.u.hook_add(UC_HOOK_CODE,setter,begin=0x0817e85e,end=0x0817e85e)
  widget=0x20034000
  for analog in (True,False,True,False):
   p.menu(0x1052 if analog else N.NUI(0x102a))
   # Poison the retired buffers; the native text paths must no longer read them.
   p.u.mem_write(0x24043d4c,b'Analog\0');p.u.mem_write(0x24043d58,b'Saw > Square > Pulse\0')
   for start,call,reg,title in ((0x0815e1aa,0x0815e1ae,UC_ARM_REG_R6,True),
                                (0x0815e1b4,0x0815e1b8,UC_ARM_REG_R4,False),
                                (0x0815e1de,0x0815e1e2,UC_ARM_REG_R4,False)):
    stop=p.stop;p.stop=call+4;p.u.reg_write(reg,widget)
    p.call(start);p.stop=stop
    self.assertEqual(seen[-1],('Virtual Analog' if title else 'Sine > Saw > Pulse') if analog else
                     ('No WAV' if title else 'Double-tap to load WAV'))
  p.u.hook_del(hook)
 def test_analog_unloaded_pane_returns_native_no_wav_label(self):
  p=UI();p.menu(0x1052);view=0xc0040000;pane=view+N.SYNTH_KNOB2;flags=0x20033000
  p.w(view,0x0819e894);p.w(pane+0x2c,view)
  p.call(UU['analog_wave_tick'],pane,flags);p.menu(N.NUI(0x102a))
  p.call(UU['analog_wave_tick'],pane,flags)
  self.assertEqual(p.u.mem_read(pane+N.WAVE(0x134),1),b'\0')
 def test_mixed_track_draws_only_the_analog_oscillator(self):
  p=UI();p.cf(TYPE1,1);view=0xc0040000;flags=0x20033000;p.w(view,0x0819e894)
  for idx,offset in enumerate((0x3550,N.SYNTH_KNOB2)):
   pane=view+offset;p.w(pane+0x2c,view);p.u.mem_write(pane+N.WAVE(0x134),b'\0')
   p.call(UU['analog_wave_tick'],pane,flags)
   self.assertEqual(p.u.mem_read(pane+N.WAVE(0x134),1),b'\1' if idx==0 else b'\0') # OSC2 keeps its native label
if __name__=='__main__':gc.disable();unittest.main(verbosity=2)
