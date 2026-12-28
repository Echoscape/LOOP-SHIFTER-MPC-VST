// Neon night-drive kit matched to the Loop Shifter logo: cyan to magenta on deep indigo.
const CYAN='#35e6ff', PINK='#ff3fd2', WHITE='#f4f3ff', SOFT='#b9b6e6', EDGE='rgba(150,140,255,.38)', PANEL='rgba(24,17,66,.88)';
const F={art:s=>`italic 900 ${s}px Exo`,b:s=>`700 ${s}px Tit`,s:s=>`600 ${s}px Tit`};
// Where a slice sits in its loop, as a colour: 0 = the loop's start (cyan) to 1 = its end (magenta).
const hue=v=>`hsl(${186+v*136} 95% ${57+Math.sin(v*Math.PI)*8}%)`;
function rng(s){return()=>{s=(s*1664525+1013904223)>>>0;return s/4294967296}}
function T(c,t,x,y,font,col=WHITE,al='center',room=0){let m=/(\d+)px/.exec(font),s=+m[1];c.font=font;while(room&&c.measureText(t).width>room){s--;c.font=font.replace(m[0],s+'px')}
 c.fillStyle=col;c.textAlign=al;c.textBaseline='middle';c.fillText(t,x,y)}
function box(c,x,y,w,h,r){c.beginPath();c.roundRect(x,y,w,h,r)}
// The logo's sky: indigo, a violet glow, a few stars and the grid running to the horizon.
function night(c,w,h,seed){let g=c.createLinearGradient(0,0,0,h);g.addColorStop(0,'#0a0726');g.addColorStop(.6,'#170c46');g.addColorStop(1,'#2a0f5c');c.fillStyle=g;c.fillRect(0,0,w,h);
 g=c.createRadialGradient(w*.55,h*.95,10,w*.55,h*.95,w*.55);g.addColorStop(0,'rgba(196,48,220,.34)');g.addColorStop(1,'rgba(120,40,220,0)');c.fillStyle=g;c.fillRect(0,0,w,h);
 const r=rng(seed);for(let i=0;i<70;i++){c.fillStyle=`rgba(220,225,255,${.12+r()*.4})`;const s=1+r()*1.6;c.fillRect(r()*w,r()*h*.6,s,s)}
 c.strokeStyle='rgba(140,90,255,.20)';c.lineWidth=1.5;const H=h*.66;for(let i=-16;i<=16;i++){c.beginPath();c.moveTo(w/2+i*34,H);c.lineTo(w/2+i*170,h);c.stroke()}
 for(let i=0;i<8;i++){const y=H+(h-H)*Math.pow(i/7,1.8);c.beginPath();c.moveTo(0,y);c.lineTo(w,y);c.stroke()}}
// A panel with two cut corners, like the badge's hexagon.
function plate(c,x,y,w,h,o={}){const k=o.cut??14;c.save();c.beginPath();c.moveTo(x+k,y);c.lineTo(x+w,y);c.lineTo(x+w,y+h-k);c.lineTo(x+w-k,y+h);c.lineTo(x,y+h);c.lineTo(x,y+k);c.closePath();
 if(o.glow){c.shadowColor=o.glow;c.shadowBlur=o.blur??12}c.fillStyle=o.fill||PANEL;c.fill();c.shadowBlur=0;c.lineWidth=o.width||2;c.strokeStyle=o.edge||EDGE;c.stroke();c.restore()}
function hex(c,x,y,R,n,size){c.save();c.beginPath();for(let i=0;i<6;i++){const a=Math.PI/6+i*Math.PI/3;c[i?'lineTo':'moveTo'](x+Math.cos(a)*R,y+Math.sin(a)*R)}c.closePath();const g=c.createLinearGradient(x-R,y,x+R,y);g.addColorStop(0,CYAN);g.addColorStop(1,PINK);
 c.fillStyle='#120b3a';c.fill();c.lineWidth=3;c.strokeStyle=g;c.stroke();c.restore();T(c,String(n),x,y+1,F.b(size),WHITE)}
// The logo's two chasing arrows.
function arrows(c,x,y,R){for(const s of[0,1]){c.save();c.translate(x,y);c.rotate(s*Math.PI);const k=s?PINK:CYAN;c.strokeStyle=c.fillStyle=k;c.shadowColor=k;c.shadowBlur=8;c.lineWidth=R*.30;c.beginPath();c.arc(0,0,R*.78,Math.PI*.12,Math.PI*.90);c.stroke();
 const a=Math.PI*.90;c.translate(Math.cos(a)*R*.78,Math.sin(a)*R*.78);c.rotate(a+Math.PI/2);c.beginPath();c.moveTo(-R*.40,-2);c.lineTo(R*.40,-2);c.lineTo(0,R*.52);c.closePath();c.fill();c.restore()}}
function chrome(c,t,x,y,s){c.save();c.font=F.art(s);c.textAlign='left';c.textBaseline='middle';const g=c.createLinearGradient(0,y-s*.42,0,y+s*.42);g.addColorStop(0,'#eafcff');g.addColorStop(.42,'#3fc9ff');g.addColorStop(.5,'#1c1a70');g.addColorStop(.56,'#ff4fd8');g.addColorStop(1,'#ffd6f6');
 c.lineJoin='round';c.lineWidth=6;c.strokeStyle='#0a0726';c.shadowColor='rgba(120,90,255,.9)';c.shadowBlur=14;c.strokeText(t,x,y);c.shadowBlur=0;c.fillStyle=g;c.fillText(t,x,y);c.restore()}
const tri=(c,x,y,r,up)=>{c.beginPath();c.moveTo(x-r,y+(up?r*.7:-r*.7));c.lineTo(x+r,y+(up?r*.7:-r*.7));c.lineTo(x,y+(up?-r*.8:r*.8));c.closePath();c.fill()};
// One slice: its colour is where it came from, its number says which slice of the loop that was. bend 1 = pitched up, 2 = down.
function slice(c,w,h,from,bend){if(from<0){box(c,1.5,1.5,w-3,h-3,7);c.fillStyle='rgba(8,5,30,.80)';c.fill();c.lineWidth=1.5;c.strokeStyle='rgba(150,140,255,.22)';c.stroke();return}
 const k=hue(from/15);box(c,1,1,w-2,h-2,7);c.fillStyle='#0b0729';c.fill();c.globalAlpha=.62;c.fillStyle=k;c.fill();c.globalAlpha=1;c.lineWidth=2;c.strokeStyle=k;c.stroke();
 c.fillStyle='rgba(8,4,34,.62)';box(c,2,h-24,w-4,22,[0,0,6,6]);c.fill();T(c,String(from+1),bend?w/2-9:w/2,h-12,F.b(20));if(bend){c.fillStyle='#fff35c';tri(c,w/2+13,h-13,8,bend==1)}}
// What is heard in the slice: tall = loud, a wedge = a hit, a block = a held sound, mirrored = backwards, several = repeats.
function wave(c,w,h,level,held,rev,reps){if(!level){c.fillStyle='rgba(255,255,255,.75)';c.fillRect(6,28,w-12,2);return}
 const mid=29,H=[0,7,12,17,22][level],full=w-10,one=(full-(reps-1)*2)/reps;c.fillStyle='rgba(255,255,255,.95)';
 for(let r=0;r<reps;r++){const x=5+r*(one+2),N=12,at=i=>{const t=i/N,u=rev?1-t:t;return Math.max(1.5,H*(held?(.82+.18*Math.cos(u*9)):Math.pow(1-u,1.7)))};
  c.beginPath();c.moveTo(x,mid);for(let i=0;i<=N;i++)c.lineTo(x+one*i/N,mid-at(i));for(let i=N;i>=0;i--)c.lineTo(x+one*i/N,mid+at(i));c.closePath();c.fill()}}
// Sliders: a neon bar that fills. from .5 = a control with its zero in the middle.
function bar(c,x,y,w,h,v,k,mid,upright){c.save();box(c,x,y,w,h,9);c.fillStyle='#080522';c.fill();c.lineWidth=2;c.strokeStyle=EDGE;c.stroke();const a=mid?Math.min(v,.5):0,b=mid?Math.max(v,.5):v,i=5;
 c.fillStyle=k;c.globalAlpha=.85;const L=(upright?h:w)-2*i;if(b-a>.004){if(upright)box(c,x+i,y+i+L*(1-b),w-2*i,L*(b-a),5);else box(c,x+i+L*a,y+i,L*(b-a),h-2*i,5);c.fill()}c.globalAlpha=1;
 if(mid){c.fillStyle='rgba(255,255,255,.55)';upright?c.fillRect(x+4,y+h/2-1,w-8,2):c.fillRect(x+w/2-1,y+4,2,h-8)}
 c.fillStyle=WHITE;if(upright){box(c,x-7,y+i+L*(1-v)-7,w+14,14,6)}else box(c,x+i+L*v-7,y-7,14,h+14,6);c.fill();c.restore()}
