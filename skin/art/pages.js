// Every picture on Loop Shifter's pages. bg(): a page's background with its fixed words. put(): one picture placed on a page.
// strip(): a picture with several frames, one under the other. Sizes and places go to layout.json for build_skins.py.
const FRAMES=41, out=[], CW=49, CH=78;
function put(name,x,y,w,h,draw){out.push({name,x,y,w,h,draw})}
function strip(name,x,y,w,h,n,draw){out.push({name,x,y,w,h,frames:n,draw:c=>{for(let i=0;i<n;i++){c.save();c.translate(0,i*h);c.beginPath();c.rect(0,0,w,h);c.clip();draw(c,i,i/(n-1));c.restore()}}})}
const bg=(name,draw)=>put(name,0,0,1280,628,draw);
// A choice or a switch: a lit plate when on, a dark one when off.
function choice(name,x,y,w,h,text,size,k=CYAN,sub){for(const on of[0,1])put(name+(on?'_on':'_off'),x-4,y-4,w+8,h+8,c=>{plate(c,4,4,w,h,on?{fill:k,edge:'#ffffff',width:3,glow:k,blur:4,cut:12}:{cut:12});
 T(c,text,4+w/2,4+h*(sub?.36:.5)+1,F.b(size),on?'#0c0730':WHITE,'center',w-16);if(sub)T(c,sub,4+w/2,4+h*.74,F.s(22),on?'#0c0730':SOFT,'center',w-14)})}
// A button that does one thing per tap.
function button(name,x,y,w,h,text,size,a,b){for(const on of[0,1])put(name+(on?'_on':'_off'),x-8,y-8,w+16,h+16,c=>{const g=c.createLinearGradient(8,0,8+w,0);g.addColorStop(0,a);g.addColorStop(1,b);plate(c,8,8,w,h,{fill:on?'#ffffff':g,edge:'#ffffff',width:2.5,glow:a,blur:8});T(c,text,8+w/2,8+h/2+1,F.b(size),'#0c0730','center',w-20)})}
// A see-through touch area that goes over words the MPC writes itself.
function glass(name,x,y,w,h,edge){for(const on of[0,1])put(name+(on?'_on':'_off'),x,y,w,h,c=>plate(c,2,2,w-4,h-4,{cut:12,fill:on&&!edge?'rgba(255,255,255,.28)':'rgba(0,0,0,.004)',edge:on?CYAN:EDGE,width:on?4:2}))}

// ---- the four lanes (REMIX shows all four; each LOOP page shows its own in the first place)
const LX=s=>204+s*50+(s>>2)*6, LY=i=>86+i*84;
strip('slice',0,0,CW,CH,49,(c,i)=>slice(c,CW,CH,i?(i-1)/3|0:-1,i?(i-1)%3:0));
strip('wave',0,0,CW,CH,81,(c,i)=>{if(i){const n=i-1;wave(c,CW,CH,n>>4,(n>>3)&1,(n>>2)&1,(n&3)+1)}});
strip('playhead',200,64,826,20,17,(c,i)=>{c.fillStyle='rgba(150,140,255,.20)';for(let s=0;s<16;s++){box(c,LX(s)-200+4,9,41,4,2);c.fill()}if(i){const x=LX(i-1)-200;c.fillStyle='#ffffff';box(c,x,6,49,10,4);c.fill()}});
put('muted',204,86,818,CH,c=>{c.fillStyle='rgba(10,6,36,.78)';c.fillRect(0,0,818,CH);T(c,'MUTED',409,CH/2+1,F.b(34),SOFT)});
for(let t=0;t<4;t++){choice('keep'+t,1036,LY(t)+4,110,70,'KEEP',30,CYAN);choice('mute'+t,1154,LY(t)+4,110,70,'MUTE',30,PINK)}
function lane(c,y,n){plate(c,14,y,184,CH,{cut:12});hex(c,42,y+55,19,n,24)}
function legend(c,x,y){const sm=(X,f,b,sh)=>{c.save();c.translate(X,y-20);c.scale(.52,.52);slice(c,CW,CH,f,b);if(sh)wave(c,CW,CH,...sh);c.restore()};
 const items=[[()=>{for(let i=0;i<3;i++)sm(i*27,i*7,0)},81,'in order'],[()=>{[9,1,14].forEach((f,i)=>sm(i*27,f,0))},81,'shuffled'],[()=>sm(0,8,0,[4,0,1,1]),27,'backwards'],[()=>sm(0,12,0,[4,0,0,3]),27,'repeats'],[()=>sm(0,3,1),27,'pitch']];
 for(const [d,w,t] of items){c.save();c.translate(x,0);d();c.restore();T(c,t,x+w+8,y,F.s(25),SOFT,'left');c.font=F.s(25);x+=w+8+c.measureText(t).width+20}}
function head(c,plain){arrows(c,40,33,22);chrome(c,'LOOP SHIFTER',74,35,42);if(!plain)legend(c,440,35)}

// ---- REMIX
bg('bg_remix',c=>{night(c,1280,628,7);head(c);for(let t=0;t<4;t++)lane(c,LY(t),t+1);
 [['WILD',812],['EVOLVE',1042]].forEach(([n,x])=>{plate(c,x,426,222,92,{cut:12});T(c,n,x+18,450,F.b(28),WHITE,'left')})});
['ORIGINAL','1','2','3','4','5','6','7','8','9','10','11'].forEach((t,i)=>choice('remix'+i,16+(i%6)*131,426+(i/6|0)*98,125,92,t,i?46:27,CYAN));
strip('wild',812+8,470,206,44,FRAMES,(c,_,v)=>bar(c,10,12,186,20,v,PINK));
strip('evolve',1042+8,470,206,44,FRAMES,(c,_,v)=>bar(c,10,12,186,20,v,CYAN));
button('new',812,526,222,90,'NEW REMIXES',38,CYAN,PINK);
button('back',1044,526,106,90,'GO BACK',28,'#b79bff','#ff8fe4');
button('to_pads',1160,526,104,90,'PADS',34,CYAN,'#b79bff');

// ---- LOOP 1 to 4
const KNOBS=[['SHUFFLE',0],['REVERSE',0],['DENSITY',0],['PITCH',0],['DYNAMICS',0],['REPEAT',0],['TUNE',1],['LEVEL',0],['PAN',1],['FILTER',1],['CRUSH',0],['DELAY',0],['REVERB',0]];
const KX=i=>i<6?16+i*102:640+(i-6)*89, KW=i=>i<6?102:89;
for(let t=0;t<4;t++)bg('bg_loop'+(t+1),c=>{night(c,1280,628,20+t);head(c);lane(c,LY(0),t+1);
 plate(c,14,176,616,300);plate(c,638,176,628,300);T(c,'REMIX THIS LOOP',34,198,F.b(26),CYAN,'left');T(c,'SOUND',658,198,F.b(26),PINK,'left');
 KNOBS.forEach(([n],i)=>T(c,n,KX(i)+KW(i)/2,230,F.b(23),WHITE,'center',KW(i)-6));
 plate(c,14,486,760,130);T(c,'WHICH LOOP PLAYS',34,508,F.b(26),CYAN,'left');plate(c,782,486,484,130);T(c,'LENGTH IN BARS',802,508,F.b(26),CYAN,'left')});
KNOBS.forEach(([n,mid],i)=>strip('knob'+i,KX(i)+KW(i)/2-34,246,68,188,FRAMES,(c,_,v)=>bar(c,20,12,28,164,v,hue(i/12),mid,true)));
put('picked',30,526,178,80,c=>plate(c,2,2,174,76,{cut:12,fill:'#33409a',edge:CYAN,width:4}));
for(let s=0;s<4;s++){glass('pick'+s,30+s*184,526,178,80,true);choice('bars'+s,798+s*115,528,107,76,['1','2','4','8'][s],40)}

// ---- LOAD
bg('bg_load',c=>{night(c,1280,628,41);plate(c,14,10,630,56,{cut:12});for(let r=0;r<6;r++)plate(c,14,76+r*79,630,73,{cut:12});
 T(c,'PICK A LOOP, THEN TAP A SLOT TO LOAD IT',660,38,F.b(28),CYAN,'left');for(let t=0;t<4;t++){hex(c,684,76+t*98+46,24,t+1,30);for(let s=0;s<4;s++)plate(c,718+s*138,76+t*98,132,92,{cut:12})}});
put('now',0,0,132,92,c=>plate(c,2,2,128,88,{cut:12,fill:'rgba(80,120,255,.40)',edge:CYAN,width:4}));
button('up',14+8,14,96,48,'UP',30,CYAN,'#9fb4ff');
const starIcon=(c,x,y,R)=>{c.beginPath();for(let i=0;i<10;i++){const a=-Math.PI/2+i*Math.PI/5,r=i%2?R*.45:R;c[i?'lineTo':'moveTo'](x+Math.cos(a)*r,y+Math.sin(a)*r)}c.closePath()};
strip('star',576,12,60,52,2,(c,i)=>{starIcon(c,30,28,20);c.lineWidth=3;c.strokeStyle='#ffe45c';if(i){c.fillStyle='#ffe45c';c.fill()}c.stroke()});
glass('star_tap',572,10,72,56);
strip('row_icon',28,0,52,60,4,(c,i)=>{if(i==1){c.fillStyle=CYAN;box(c,6,16,18,10,3);c.fill();box(c,6,21,40,26,5);c.fill()}
 if(i>1){c.fillStyle=i==3?'#ffe45c':PINK;[10,22,34,18,28,12].forEach((h,k)=>{box(c,5+k*7.4,31-h/2,5,h,2.5);c.fill()})}});
put('row_chosen',14,0,630,73,c=>plate(c,2,2,626,69,{cut:12,fill:'rgba(255,228,92,.16)',edge:'#ffe45c',width:4}));
for(let r=0;r<6;r++)glass('row'+r,14,76+r*79,630,73);
choice('list_back',14,554,308,62,'PREVIOUS',30);choice('list_more',336,554,308,62,'MORE',30);
for(let t=0;t<4;t++)for(let s=0;s<4;s++)glass(`slot${t}_${s}`,718+s*138,76+t*98,132,92);
choice('listen',660,480,296,136,'LISTEN FIRST',36,'#ffe45c','hear a loop when you tap it');choice('auto',968,480,296,136,'AUTO LENGTH',36,CYAN,'works out the bars for you');

// ---- MIX
const MIXER=[['LOOP 1',0],['LOOP 2',0],['LOOP 3',0],['LOOP 4',0],['OUTPUT',0],['SWING',0],['EVOLVE',0],['ECHOES',0],['REVERB SIZE',0]], MX=i=>16+i*139;
bg('bg_mix',c=>{night(c,1280,628,63);MIXER.forEach(([n],i)=>{plate(c,MX(i),12,133,400,{cut:14});T(c,n,MX(i)+66,40,F.b(27),i<4?hue(i/3*.9):WHITE,'center',118)});
 [['ECHO TIME',16,484],['WHEN IT PLAYS',508,374],['MPC TEMPO CHANGES',890,374]].forEach(([t,x,w])=>{plate(c,x,422,w,194);T(c,t,x+20,446,F.b(26),CYAN,'left')})});
MIXER.forEach((_,i)=>strip('mix'+i,MX(i)+27,62,78,296,FRAMES,(c,_,v)=>bar(c,22,12,34,272,v,i<4?hue(i/3*.9):i==4?WHITE:i<7?PINK:'#b79bff',0,true)));
['1/16','1/8','1/8 DOT','1/4','1/4 DOT','1/2'].forEach((t,i)=>choice('echo'+i,30+(i%3)*153,468+(i/3|0)*70,146,62,t,32));
choice('play0',522,468,346,62,'WITH THE MPC',30);choice('play1',522,538,346,62,'WHILE A PAD IS HELD',30);
choice('sync0',904,468,346,62,'KEEP THE PITCH',30);choice('sync1',904,538,346,62,'PITCH FOLLOWS TEMPO',30);

// ---- PADS (2.3): the pad with what each corner does, and beside it the four loops, so a held corner is seen as well as heard
const TWISTS=['NOTHING','SHUFFLE','REVERSE','REPEAT','THIN OUT','OCTAVE UP','OCTAVE DOWN','FREEZE','ORIGINAL'], PX=14, PY=82, QW=196, QH=164;
bg('bg_pads',c=>{night(c,1280,628,85);head(c);
 for(let t=0;t<4;t++)hex(c,428,LY(t)+39,17,t+1,22);
 plate(c,540,432,440,186);T(c,'HOLD A PAD',560,456,F.b(28),CYAN,'left');['Its note picks the remix.','Its corner twists it while you hold.','A loop on KEEP stays as it is.','Double-tap a corner to change it.','The track\'s own MPE must be on too.'].forEach((t,i)=>T(c,t,560,488+i*28,F.s(25),i<4?WHITE:'#fff35c','left'));
 plate(c,988,432,278,186);['LEFT-RIGHT','UP-DOWN','PRESS'].forEach((t,i)=>T(c,t,1008,454+i*33,F.b(25),SOFT,'left'))});
button('to_mpe',998,560,88,50,'MPE',28,'#b79bff','#ff8fe4');button('to_cables',1100,560,156,50,'CABLES',28,CYAN,PINK);button('from_cables',1140,10,126,50,'PADS',28,CYAN,'#b79bff');
strip('pad',PX,PY,2*QW,2*QH,6,(c,i)=>{for(let k=0;k<4;k++){const x=(k%2)*QW,y=(k>>1)*QH,on=i==k+2;
 plate(c,x+4,y+4,QW-8,QH-8,on?{fill:'#5a2f9e',edge:'#ffffff',width:5,cut:18}:{cut:18,fill:i?'rgba(38,26,98,.95)':'rgba(16,11,46,.92)',edge:i?(k%2?PINK:CYAN):EDGE,width:i?3:2})}});
function twist(c,i,w,h){const m=w/2,y=h*.40;c.save();c.lineCap='round';c.lineJoin='round';
 const arrow=(x0,y0,x1,y1,k)=>{const a=Math.atan2(y1-y0,x1-x0);c.strokeStyle=k;c.lineWidth=7;c.beginPath();c.moveTo(x0,y0);c.lineTo(x1,y1);for(const s of[2.5,-2.5]){c.moveTo(x1+18*Math.cos(a+s),y1+18*Math.sin(a+s));c.lineTo(x1,y1)}c.stroke()};
 const cell=(x,k,X=26,H=52,a=1)=>{c.globalAlpha=a;box(c,x-X/2,y-H/2,X,H,6);c.fillStyle=k<0?'rgba(8,5,30,.8)':hue(k);c.fill();if(k<0){c.lineWidth=2;c.strokeStyle='rgba(185,182,230,.6)';c.stroke()}c.globalAlpha=1};
 if(i==0){c.strokeStyle=SOFT;c.lineWidth=6;c.beginPath();c.moveTo(m-18,y);c.lineTo(m+18,y);c.stroke()}
 if(i==1)[.65,.1,1,.35].forEach((k,n)=>cell(m-48+n*32,k));
 if(i==2)arrow(m+48,y,m-48,y,'#ffffff');
 if(i==3)[0,1,2,3].forEach(n=>cell(m-48+n*32,.12,22,52-n*9,1-n*.17));
 if(i==4)[0,-1,-1,1].forEach((k,n)=>cell(m-48+n*32,k));
 if(i==5)arrow(m,y+30,m,y-30,'#fff35c');if(i==6)arrow(m,y-30,m,y+30,'#fff35c');
 if(i==7)[0,1,2,3].forEach(n=>cell(m-48+n*32,.55));
 if(i==8)[0,.33,.66,1].forEach((k,n)=>cell(m-48+n*32,k));
 c.restore();T(c,TWISTS[i],m,h*.80,F.b(27),i?WHITE:SOFT,'center',w-20)}
strip('twist',0,0,QW,QH,9,(c,i)=>twist(c,i,QW,QH));
choice('pads',18,436,192,178,'MPCe PADS',36,CYAN,'tap: on / off');
choice('hit',222,436,304,84,'HIT',36,PINK,'keeps the corner you strike');choice('slide',222,530,304,84,'SLIDE',36,PINK,'blends as your finger moves');

// ---- CABLES (2.3): six cables, each from a source to a target, and two LFOs
const SOURCES=['OFF','LFO 1','LFO 2','BAR','LOOP 1 BEAT','STEP RANDOM','PAD PRESS','PAD LEFT-RIGHT','PAD UP-DOWN','MOD WHEEL'], TARGETS=['','ALL','1','2','3','4','TUNE','FILT','CRUSH','ECHO','VERB','WILD','SHUF','REV','DENS','RPT'];
const RX=i=>14+(i/3|0)*634, RY=i=>76+(i%3)*134, SHAPES=['SINE','TRIANGLE','RAMP UP','RAMP DOWN','SQUARE','RANDOM','DRIFT'], RATES=['1/16','1/8','1/4','1/2','1 BAR','2 BARS','4 BARS','8 BARS'];
const IC=88, CX=112, CWD=394;
bg('bg_cables',c=>{night(c,1280,628,97);head(c,1);T(c,'Double-tap a square to choose. Drag a cable for how much.',400,35,F.s(26),SOFT,'left');for(let i=0;i<6;i++){plate(c,RX(i),RY(i),618,126);c.fillStyle='rgba(185,182,230,.45)';for(let k=0;k<27;k++){c.beginPath();c.arc(RX(i)+CX+10+k*(CWD-20)/26,RY(i)+50,2,0,7);c.fill()}}
 for(let l=0;l<2;l++){plate(c,RX(l*3),484,618,134);T(c,'LFO '+(l+1),RX(l*3)+22,551,F.b(34),l?PINK:CYAN,'left')}});
const wavy=[t=>Math.sin(t*6.283),t=>t<.25?4*t:t<.75?2-4*t:4*t-4,t=>2*t-1,t=>1-2*t,t=>t<.5?1:-1,t=>[.5,-.8,.9,-.2,.1][Math.min(4,t*5|0)],t=>.8*Math.sin(t*5)*Math.cos(t*9+1)];
const curve=(c,x,y,w,h,f)=>{c.beginPath();for(let i=0;i<=80;i++)c[i?'lineTo':'moveTo'](x+w*i/80,y-h*f(Math.min(.9999,i/80)));c.stroke()};
const socket=(c,k,on)=>plate(c,3,3,IC-6,IC-6,{cut:14,fill:on?'rgba(30,20,84,.98)':'rgba(10,7,34,.95)',edge:on?k:EDGE,width:3});
strip('source',0,0,IC,IC,10,(c,i)=>{socket(c,CYAN,i);const m=IC/2;c.strokeStyle=c.fillStyle=i?WHITE:SOFT;c.lineWidth=4.5;c.lineCap=c.lineJoin='round';
 const ar=(x,y)=>{const a=Math.atan2(y,x);c.beginPath();c.moveTo(m,m);c.lineTo(m+x,m+y);for(const s of[2.5,-2.5]){c.moveTo(m+x+11*Math.cos(a+s),m+y+11*Math.sin(a+s));c.lineTo(m+x,m+y)}c.stroke()};
 if(!i){c.beginPath();c.moveTo(m-12,m);c.lineTo(m+12,m);c.moveTo(m,m-12);c.lineTo(m,m+12);c.stroke()}
 if(i==1)curve(c,m-26,m,52,17,t=>Math.sin(t*6.283));if(i==2)curve(c,m-26,m,52,17,t=>4*Math.abs((t*1.5+.25)%1-.5)-1);if(i==3)curve(c,m-26,m,52,17,t=>2*t-1);
 if(i==4)curve(c,m-26,m,52,19,t=>-1+2*(t<.1?t/.1:Math.exp((.1-t)*4)));
 if(i==5){box(c,m-21,m-21,42,42,8);c.stroke();for(const [x,y] of[[-1,-1],[1,1],[0,0],[1,-1],[-1,1]]){c.beginPath();c.arc(m+x*11,m+y*11,4,0,7);c.fill()}}
 if(i==6){box(c,m-24,m+10,48,12,4);c.stroke();c.beginPath();c.moveTo(m,m-24);c.lineTo(m,m+1);c.moveTo(m-9,m-8);c.lineTo(m,m+1);c.lineTo(m+9,m-8);c.stroke()}
 if(i==7){ar(-27,0);ar(27,0)}if(i==8){ar(0,-27);ar(0,27)}if(i==9){box(c,m-12,m-25,24,50,11);c.stroke();c.beginPath();c.moveTo(m-5,m-7);c.lineTo(m+5,m-7);c.stroke()}});
strip('target',0,0,IC,IC,16,(c,i)=>{socket(c,PINK,i);const m=IC/2;if(!i){c.strokeStyle=SOFT;c.lineWidth=4.5;c.lineCap='round';c.beginPath();c.moveTo(m-12,m);c.lineTo(m+12,m);c.moveTo(m,m-12);c.lineTo(m,m+12);c.stroke();return}
 if(i>1&&i<6){hex(c,m,m,27,TARGETS[i],34);return}T(c,i==1?'VOL':TARGETS[i],m,m+1,F.b(26),WHITE,'center',IC-18)});
// Thicker and brighter with more amount: pink pushes up, cyan pulls down, a thin grey wire does nothing.
strip('cable',0,0,CWD,80,41,(c,i)=>{const v=(i-20)/20,a=Math.abs(v),k=a<.02?'#8d89b8':v>0?PINK:CYAN,Y=x=>40+(v>0?-1:1)*9*a*Math.sin(Math.PI*x);c.lineCap='round';c.strokeStyle=c.fillStyle=k;c.lineWidth=3+9*a;
 if(a>=.02){c.shadowColor=k;c.shadowBlur=9}c.beginPath();for(let n=0;n<=60;n++)c[n?'lineTo':'moveTo'](12+(CWD-24)*n/60,Y(n/60));c.stroke();c.shadowBlur=0;for(const x of[12,CWD-12]){c.beginPath();c.arc(x,40,8,0,7);c.fill()}
 if(a>=.02){c.fillStyle='#fff';for(const n of[.3,.7])tri(c,12+(CWD-24)*n,Y(n),7+5*a,v>0)}});
strip('shape',0,0,220,110,7,(c,i)=>{box(c,3,3,214,104,12);c.fillStyle='rgba(10,7,34,.95)';c.fill();c.lineWidth=2;c.strokeStyle=EDGE;c.stroke();c.strokeStyle=WHITE;c.lineWidth=4.5;c.lineCap=c.lineJoin='round';curve(c,30,40,160,24,wavy[i]);T(c,SHAPES[i],110,87,F.b(26),SOFT)});
strip('rate',0,0,220,110,8,(c,i)=>{box(c,3,3,214,104,12);c.fillStyle='rgba(10,7,34,.95)';c.fill();c.lineWidth=2;c.strokeStyle=EDGE;c.stroke();T(c,RATES[i],110,42,F.b(44));for(let k=0;k<8;k++){c.fillStyle=k==i?PINK:'rgba(185,182,230,.3)';box(c,31+k*20,82,16,10,4);c.fill()}});

async function names(){await Promise.all(['italic 900 20px Exo','600 20px Tit','700 20px Tit'].map(f=>document.fonts.load(f)));return out.map(({name,x,y,w,h,frames})=>({name,x,y,w,h,frames:frames||1}))}
function render(name){const o=out.find(o=>o.name==name),k=document.createElement('canvas');k.width=o.w;k.height=o.h*(o.frames||1);o.draw(k.getContext('2d'));return k.toDataURL('image/png').split(',')[1]}
