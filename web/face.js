// The Character Lab's drawing code, unchanged from web/reference/character-lab.html, with its constants loaded from the
// device's catalog. The Lab and the image tests both use this file, so tests compare against what the Lab really draws.
const TAU=Math.PI*2,clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
const clone=o=>JSON.parse(JSON.stringify(o));

/* ---------- vocabulary ---------- */
let NEUTRAL,RANGE,ST,FLAIR,ANTENNA,ORBIT,RUNES,SWEAT,ALIAS,GESTURES,EYES,PARTS,PART_NOTE,LAYOUT,PALETTE,PERS,PRESETS,WEATHER;
const map=(o,f)=>Object.fromEntries(Object.entries(o).map(([k,v])=>[k,f(v)]));

// `catalog` is GET /api/catalog, and `characters` the whole recipes by id.
function loadVocabulary(catalog,characters){
 NEUTRAL=map(catalog.params,p=>p.neutral);
 RANGE=map(catalog.params,p=>[p.min,p.max,p.group]);
 // g group, a aliases (name or name@intensity), t targets at intensity 1, m motion [type,amp,freq], fx [overlay,threshold], gl [eye glyph,threshold]
 ST=map(catalog.states,s=>({g:s.group,a:Object.entries(s.aliases).map(([n,i])=>i==null?n:n+'@'+i),t:s.targets,m:[s.motion.type,s.motion.amplitude,s.motion.hz],
  ...(s.effect&&{fx:[s.effect.type,s.effect.from]}),...(s.glyph&&{gl:[s.glyph.type,s.glyph.from]}),...(s.blinks===false&&{noBlink:1})}));
 FLAIR=Object.fromEntries(['feathers','steam','fireworks'].map(f=>[f,map(catalog.states,s=>s[f])]));ANTENNA=map(catalog.states,s=>s.antenna);ORBIT=map(catalog.states,s=>s.orbit);RUNES=map(catalog.states,s=>s.runes);SWEAT=map(catalog.states,s=>s.sweat);
 ALIAS={};
 for(const [k,s] of Object.entries(catalog.states)){ALIAS[k]={state:k};for(const [n,i] of Object.entries(s.aliases))ALIAS[n]={state:k,intensity:i??undefined}}
 GESTURES=catalog.gestures;
 EYES=map(catalog.eyes,({ellipse,...e})=>({...e,...(ellipse&&{e:1})}));
 PARTS=map(catalog.parts,p=>p.values);
 PART_NOTE=map(catalog.parts,p=>p.note);
 LAYOUT=catalog.layout.map(s=>[s.label,s.part,Object.entries(s.fields).map(([k,f])=>[k,f.min,f.max,f.step,f.label])]);
 PALETTE=catalog.palette;
 PERS=map(catalog.personality,p=>[p.min,p.max,p.label]);
 WEATHER=catalog.weather;
 PRESETS=characters}

/* ---------- drawing ---------- */
function rr(c,x,y,w,h,r){r=Math.max(0,Math.min(r,w/2,h/2));c.beginPath();c.moveTo(x+r,y);c.arcTo(x+w,y,x+w,y+h,r);c.arcTo(x+w,y+h,x,y+h,r);c.arcTo(x,y+h,x,y,r);c.arcTo(x,y,x+w,y,r);c.closePath()}
function eyePath(c,type,w,h){const d=EYES[type];
 if(type==='almond'){c.beginPath();c.moveTo(-w/2,h*.05);c.lineTo(-w*.28,-h/2);c.lineTo(w*.38,-h/2);c.lineTo(w/2,-h*.12);c.lineTo(w*.3,h/2);c.lineTo(-w*.36,h/2);c.closePath();return}
 if(type==='diamond'){c.beginPath();c.moveTo(0,-h/2);c.lineTo(w/2,0);c.lineTo(0,h/2);c.lineTo(-w/2,0);c.closePath();return}
 if(type==='hexagon'){c.beginPath();for(let i=0;i<6;i++){const a=i*Math.PI/3;c[i?'lineTo':'moveTo'](Math.cos(a)*w/2,Math.sin(a)*h/2)}c.closePath();return}
 if(d.e||d.ring){c.beginPath();c.ellipse(0,0,w/2,h/2,0,0,TAU);return}
 rr(c,-w/2,-h/2,w,h,d.r*Math.min(w/d.w,h/d.h))}
function heart(c,x,y,m){c.beginPath();c.moveTo(x,y+m*.32);c.bezierCurveTo(x-m*.62,y-m*.05,x-m*.36,y-m*.58,x,y-m*.24);c.bezierCurveTo(x+m*.36,y-m*.58,x+m*.62,y-m*.05,x,y+m*.32);c.fill()}
function star(c,x,y,s){c.beginPath();c.moveTo(x,y-s);c.quadraticCurveTo(x,y,x+s,y);c.quadraticCurveTo(x,y,x,y+s);c.quadraticCurveTo(x,y,x-s,y);c.quadraticCurveTo(x,y,x,y-s);c.fill()}
function drop(c,x,y,r){c.beginPath();c.moveTo(x,y-r*1.8);c.quadraticCurveTo(x+r*1.1,y-r*.3,x+r,y+r*.2);c.arc(x,y+r*.2,r,0,Math.PI);c.quadraticCurveTo(x-r*1.1,y-r*.3,x,y-r*1.8);c.fill()}

function drawGlyph(c,type,w,h,col,t){const m=Math.min(w,h)*1.05;c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';
 if(type==='heart'){const s=1+.07*Math.sin(t*6);c.save();c.scale(s,s);heart(c,0,m*.05,m*1.15);c.restore()}
 else if(type==='spiral'){c.lineWidth=m*.08;c.beginPath();for(let a=0;a<=5*Math.PI;a+=.15){const r=a/(5*Math.PI)*m*.5,x=Math.cos(a+t*5)*r,y=Math.sin(a+t*5)*r;a?c.lineTo(x,y):c.moveTo(x,y)}c.stroke()}
 else if(type==='x'){c.lineWidth=m*.14;const q=m*.32;c.beginPath();c.moveTo(-q,-q);c.lineTo(q,q);c.moveTo(q,-q);c.lineTo(-q,q);c.stroke()}}

function drawPupil(c,R,P,w,h,flip){const pt=R.parts,pal=R.palette,style=pt.pupil,hl=pt.highlight==='on',b=Math.min(w,h),sc=P.pupilScale;
 if(style==='none'){if(hl){c.globalAlpha=.55;c.fillStyle=pal.hl;c.beginPath();c.arc(-w*.2*flip,-h*.24,b*.1,0,TAU);c.fill();c.globalAlpha=1}return}
 const r=style==='iris'?b*.36*sc:style==='slit'?b*.12:b*.24*sc;
 const px=P.gazeX*flip*Math.max(0,(w/2-r*1.1)*.78),py=P.gazeY*Math.max(0,(h/2-r*1.1)*.72);
 c.fillStyle=pal.pupil;c.strokeStyle=pal.pupil;
 if(style==='dot'){c.beginPath();c.arc(px,py,r,0,TAU);c.fill()}
 else if(style==='iris'){c.fillStyle=pal.iris;c.beginPath();c.arc(px,py,r,0,TAU);c.fill();c.fillStyle=pal.pupil;c.beginPath();c.arc(px,py,r*.5,0,TAU);c.fill()}
 else if(style==='slit'){c.beginPath();c.ellipse(px,py,b*.08*sc,h*.36,0,0,TAU);c.fill()}
 else if(style==='ring'){c.lineWidth=r*.35;c.beginPath();c.arc(px,py,r*.85,0,TAU);c.stroke()}
 if(hl&&style!=='slit'){c.fillStyle=pal.hl;c.beginPath();c.arc(px-r*.38*flip,py-r*.4,r*.28,0,TAU);c.fill();
  if(pt.eye==='anime'){c.beginPath();c.arc(px+r*.34*flip,py+r*.36,r*.13,0,TAU);c.fill()}}}

function drawBrow(c,type,curve,col,k){c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';c.lineJoin='round';
 switch(type){
 case 'flat_bar':rr(c,-52*k,-8*k,104*k,16*k,8*k);c.fill();break;
 case 'thick_block':rr(c,-55*k,-13*k,110*k,26*k,4*k);c.fill();break;
 case 'arched_thin':c.lineWidth=10*k;c.beginPath();c.moveTo(-55*k,8*k);c.quadraticCurveTo(-5*k,(-16-curve*22)*k,55*k,8*k);c.stroke();break;
 case 'tapered_blade':c.beginPath();c.moveTo(56*k,-12*k);c.quadraticCurveTo(0,(-10-curve*14)*k,-56*k,-2*k);c.lineTo(-56*k,3*k);c.quadraticCurveTo(0,(-2-curve*14)*k,56*k,12*k);c.closePath();c.fill();break;
 case 'chevron':c.lineWidth=14*k;c.lineJoin='miter';c.beginPath();c.moveTo(-54*k,8*k);c.lineTo(0,(-8-curve*12)*k);c.lineTo(54*k,8*k);c.stroke();break;
 case 'pill':rr(c,-10*k,-9*k,58*k,18*k,9*k);c.fill();break;
 case 'brush':c.beginPath();c.moveTo(-58*k,8*k);c.quadraticCurveTo(0,(-26-curve*18)*k,58*k,2*k);c.quadraticCurveTo(0,(-4-curve*18)*k,-58*k,8*k);c.closePath();c.fill();break;
 case 'maro':c.beginPath();c.ellipse(18*k,0,21*k,12*k,0,0,TAU);c.fill();break;
 case 'dotted':for(const x of [-38,0,38]){const y=-(1-(x/56)**2)*curve*12;c.beginPath();c.arc(x*k,y*k,7.5*k,0,TAU);c.fill()}break}}

function eyeDims(R,P){const d=EYES[R.parts.eye],es=R.layout.eyeScale*(R.layout.mono?1.35:1);return {d,es,w:d.w*es*P.eyeSX,h:d.h*es*P.eyeSY}}

function drawEye(c,R,P,s,lidC,t){
 const pal=R.palette,L=R.layout,pt=R.parts,{d,es,w,h}=eyeDims(R,P),flip=s>0?-1:1;
 const shift=pt.pupil==='none'?24:8,cx=L.eyeX+s*L.spacing+P.gazeX*shift,cy=L.eyeY+P.gazeY*shift*.8;
 let lid=P.lidTop+(s<0?P.lidAsym:s>0?-P.lidAsym*.6:0);
 if(d.minLid)lid=Math.max(lid,d.minLid-(P.eyeSY-1)*1.6);
 lid=clamp(Math.max(lid,P.blink||0,s<=0?P.winkL||0:0),0,1);
 const by=P.browY+(s<0?-P.browAsym/2:s>0?P.browAsym/2:0);
 c.save();c.translate(cx,cy);c.scale(flip,1);
 if(P._glyph)drawGlyph(c,P._glyph,w,h,pal.eye,t);
 else{
  c.save();eyePath(c,pt.eye,w,h);c.clip();
  if(lid<.995){
   c.save();c.rotate(P.lidTilt*Math.PI/180);c.beginPath();c.rect(-w*2,-h/2+lid*h,w*4,h*3);c.restore();c.clip();
   if(P.lidBot>.002){const top=h/2-P.lidBot*h;c.beginPath();c.rect(-w*2,-h*2,w*4,h*4);
    if(P.lowArc>.01){const ry=h*(1.1-P.lowArc*.6),rx=w*(.95-P.lowArc*.2),cy=top+ry;c.moveTo(-w*2,cy);c.lineTo(-rx,cy);c.ellipse(0,cy,rx,ry,0,Math.PI,TAU);c.lineTo(w*2,cy);c.lineTo(w*2,h*2);c.lineTo(-w*2,h*2);c.closePath()}
    else c.rect(-w*2,top,w*4,h*2);
    c.clip('evenodd')}
   if(d.ring){c.strokeStyle=pal.eye;c.lineWidth=18*es;c.beginPath();c.ellipse(0,0,Math.max(1,w/2-9*es),Math.max(1,h/2-9*es),0,0,TAU);c.stroke()}
   else{c.fillStyle=pal.eye;c.fillRect(-w,-h,2*w,2*h)}
   drawPupil(c,R,P,w,h,flip)}
  c.restore();
  if(lid>.9){c.globalAlpha=clamp((lid-.9)/.1,0,1);c.strokeStyle=pal.eye;c.lineCap='round';c.lineWidth=7*es;c.beginPath();c.moveTo(-w*.42,h*.3);c.quadraticCurveTo(0,h*.42,w*.42,h*.3);c.stroke();c.globalAlpha=1}
  }
 if(pt.brow!=='none'){const y=-h/2-L.browGap*es+by,k=es*L.browScale;
  if(L.mono){for(const m of [1,-1]){c.save();c.scale(m,1);c.translate(-34*es+L.browX,y);c.rotate(P.browTilt*Math.PI/180);c.scale(.62,1);drawBrow(c,pt.brow,P.browCurve,pal.feature,k);c.restore()}}
  else{c.save();c.translate(L.browX,y);c.rotate(P.browTilt*Math.PI/180);drawBrow(c,pt.brow,P.browCurve,pal.feature,k);c.restore()}}
 c.restore()}

function mouthShape(c,w,ly,ry,cx,up,o){const top=up*.55-o*8,bot=up+o*76;c.beginPath();c.moveTo(-w/2,ly);c.quadraticCurveTo(cx,top,w/2,ry);c.quadraticCurveTo(cx,bot,-w/2,ly);c.closePath()}
const shade=(hex,k)=>'#'+[1,3,5].map(i=>Math.round(parseInt(hex.slice(i,i+2),16)*k).toString(16).padStart(2,'0')).join('');
/* ---------- the loader plate ---------- */
// A cargo loader's cage around the display. It stays put while the head moves.
function drawCage(c,pal,t){const dark=shade(pal.bg,.5),lamp='#ff9a1f',on=cycle(t,1)<.5;
 for(const s of [-1,1]){c.fillStyle=pal.fx;c.fillRect(s<0?-240:210,-240,30,480);c.fillStyle=dark;c.beginPath();
  for(let i=0;i<8;i++){const y=-216+i*60;c.moveTo(s*210,y);c.lineTo(s*240,y-26);c.lineTo(s*240,y);c.lineTo(s*210,y+26);c.closePath()}c.fill()}
 c.fillStyle=pal.fx;c.fillRect(-240,-240,480,22);c.fillStyle=dark;c.fillRect(-240,-218,480,4);
 c.fillStyle=on?lamp:shade(lamp,.5);c.beginPath();c.moveTo(-188,-214);c.bezierCurveTo(-188,-178,-156,-178,-156,-214);c.closePath();c.fill()}
// A head turned a little to the right, with curls all round and a stray one that a sigh blows up.
function drawOperator(c,R,P){const L=R.layout,pal=R.palette,x=L.eyeX,y=L.eyeY,m=L.mouthY,hair=pal.hair,lock=shade(hair,.72),line=shade(pal.plate,.74);
 const curls=at=>{let [a,b]=at[0];c.moveTo(x+a,y+b);for(const [p,q] of at){c.quadraticCurveTo(x+(a+p)/2+(q-b)*.7,y+(b+q)/2-(p-a)*.7,x+p,y+q);a=p;b=q}c.closePath()};
 c.lineCap='round';c.lineJoin='round';
 c.fillStyle=hair;c.beginPath();curls([[-60,226],[-106,226],[-144,196],[-160,152],[-168,104],[-166,54],[-154,6],[-116,-40]]);curls([[66,150],[104,136],[124,168],[124,208],[104,238],[56,246]]);c.fill();
 c.fillStyle=line;c.beginPath();c.moveTo(x-70,m-10);c.lineTo(x+52,m+40);c.lineTo(x+66,420);c.lineTo(x-86,420);c.closePath();c.fill();
 c.fillStyle=pal.plate;c.beginPath();c.moveTo(x-20,y-128);c.bezierCurveTo(x+60,y-132,x+114,y-104,x+120,y-50);c.bezierCurveTo(x+122,y-30,x+108,y-16,x+109,y+4);
 c.bezierCurveTo(x+110,y+22,x+134,y+34,x+128,y+60);c.bezierCurveTo(x+124,y+84,x+102,m-36,x+100,m-4);c.bezierCurveTo(x+99,m+24,x+94,m+46,x+80,m+64);
 c.bezierCurveTo(x+64,m+82,x+20,m+82,x,m+70);c.lineTo(x-86,m+16);c.bezierCurveTo(x-108,m-6,x-114,y+70,x-116,y+20);c.bezierCurveTo(x-122,y-70,x-90,y-126,x-20,y-128);c.closePath();c.fill();
 c.strokeStyle=line;c.lineWidth=6;c.beginPath();c.moveTo(x-96,m-50);c.quadraticCurveTo(x-74,m-34,x-62,m+4);c.moveTo(x+44,m+56);c.lineTo(x+43,m+66);c.stroke();
 c.fillStyle=hair;c.beginPath();curls([[-108,34],[-136,2],[-146,-42],[-128,-86],[-92,-120],[-46,-138],[2,-142],[48,-134],[90,-112],[120,-76],[116,-48],[94,-84],[58,-100],[16,-104],[-28,-102],[-66,-92],[-94,-58],[-104,-12],[-108,34]]);c.fill();
 c.strokeStyle=lock;c.lineWidth=5;c.beginPath();for(const [dx,dy] of [[-126,-36],[-142,44],[-138,122],[-24,-118]]){c.moveTo(x+dx+15,y+dy);c.bezierCurveTo(x+dx+10,y+dy+24,x+dx-28,y+dy+14,x+dx-6,y+dy-14)}c.stroke();
 const k=P.puff||0,ex=20+110*k,ey=-52-84*k;
 c.strokeStyle=mix(hair,lock,Math.min(1,k*2));c.lineWidth=10;c.beginPath();c.moveTo(x+10,y-104);c.bezierCurveTo(x-14+50*k,y-76-84*k,x+ex-14-16*k,y+ey+8-6*k,x+ex,y+ey);c.bezierCurveTo(x+ex+13,y+ey-9,x+ex+10,y+ey-24,x+ex-1,y+ey-19);c.stroke()}
function drawBeak(c,R,P){const col=R.palette.beak,dark=shade(col,.78),W=72*(.55+.45*P.mouthWidth),cv=P.mouthCurve,op=clamp(P.mouthOpen,0,1),sk=P.mouthSkew;
 const l=-cv*13-sk*9,r=-cv*13+sk*9,lip=13+cv*7,drop=lip+9+op*46,in_=W*.6;
 const jaw=(x,y)=>{c.beginPath();c.moveTo(-x,4);c.bezierCurveTo(-x*.95,y*.75,-x*.5,y,0,y);c.bezierCurveTo(x*.5,y,x*.95,y*.75,x,4);c.closePath()};
 c.rotate(sk*.05);
 c.fillStyle=dark;jaw(in_+7,drop+7);c.fill();
 if(op>.04){c.save();jaw(in_-3,drop-3);c.clip();c.fillStyle='#6b1f2a';c.fillRect(-W,-10,2*W,120);c.fillStyle='#ff7f86';c.beginPath();c.ellipse(0,drop+6,in_*.6,10+op*16,0,0,TAU);c.fill();c.restore()}
 c.fillStyle=col;c.beginPath();c.moveTo(-W,l-4);
 c.bezierCurveTo(-W*.8,l-16,-W*.5,-12,-W*.36,-26);c.bezierCurveTo(-W*.2,-42,W*.2,-42,W*.36,-26);c.bezierCurveTo(W*.5,-12,W*.8,r-16,W,r-4);
 c.bezierCurveTo(W*1.14,r+6,W*1.04,r+20,W*.86,r+19);c.bezierCurveTo(W*.6,r*.4+17,W*.3,lip,0,lip);c.bezierCurveTo(-W*.3,lip,-W*.6,l*.4+17,-W*.86,l+19);c.bezierCurveTo(-W*1.04,l+20,-W*1.14,l+6,-W,l-4);c.closePath();c.fill();
 c.fillStyle=dark;for(const s of [-1,1]){c.beginPath();c.ellipse(s*W*.15,-19,3.2,5,s*.35,0,TAU);c.fill()}}
function drawMouth(c,R,P,bgC,t){const pt=R.parts,type=pt.mouth;if(type==='none')return;const L=R.layout,col=R.palette.feature,hl=R.palette.hl;
 c.save();c.translate(L.mouthX,L.mouthY);c.scale(L.mouthScale,L.mouthScale);
 const w=120*P.mouthWidth*(type==='tiny'?.45:type==='cat'?.6:1),cv=P.mouthCurve,sk=P.mouthSkew,op=clamp(P.mouthOpen,0,1),ly=-sk*10,ry=sk*10,cx=sk*w*.15,up=cv*42;
 c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';c.lineJoin='round';
 if(type==='beak')drawBeak(c,R,P);
 else if(type==='grille'){const hh=16+op*54,ww=w*1.1;c.rotate(sk*.12);c.translate(0,-cv*6);rr(c,-ww/2,-hh/2,ww,hh,Math.min(10,hh/2));c.fill();c.fillStyle=bgC;for(let i=1;i<6;i++)c.fillRect(-ww/2+i*ww/6-2.5,-hh/2+4,5,hh-8)}
 else if(type==='grit'){const clench=clamp((P.browTilt-3.5)/3,0,1),hh=clench*30+Math.max(0,op-.25*clench)*66,mid=up*.8,lips=mix(col,R.palette.blush,.45);c.strokeStyle=lips;
  if(hh<5){c.lineWidth=12;c.beginPath();c.moveTo(-w/2,ly);c.quadraticCurveTo(cx,mid,w/2,ry);c.stroke()}
  else{const band=(a,b)=>{c.beginPath();c.moveTo(-w/2,ly+a*.7);c.quadraticCurveTo(cx,mid+a*1.3,w/2,ry+a*.7);c.lineTo(w/2,ry+b*.7);c.quadraticCurveTo(cx,mid+b*1.3,-w/2,ly+b*.7);c.closePath()};
   const top=Math.min(hh/2-1.5,9+5*clench),low=Math.min(hh/2-1.5,14*clench);
   c.fillStyle='#6b1f2a';band(-hh/2,hh/2);c.fill();c.fillStyle=hl;band(-hh/2,-hh/2+top);c.fill();if(low>1){band(hh/2-low,hh/2);c.fill()}
   if(clench>.3){c.strokeStyle=shade(hl,.6);c.lineWidth=2.5;for(const upper of [true,false]){c.beginPath();
    for(let i=-2;i<=2;i++){const u=.5+i/6,b=2*u*(1-u),k=.7+.6*b,yy=(1-u)**2*ly+b*mid+u*u*ry,xx=-w/2*(1-u)**2+b*cx+w/2*u*u;c.moveTo(xx,yy+(upper?-hh/2:hh/2-low)*k);c.lineTo(xx,yy+(upper?-hh/2+top:hh/2)*k)}c.stroke()}}
   c.strokeStyle=lips;c.lineWidth=9;band(-hh/2,hh/2);c.stroke()}}
 else if(type==='cat'){const a=w/2;c.lineWidth=8;c.beginPath();c.moveTo(-a,ly-cv*6);c.quadraticCurveTo(-a/2,14+cv*12,0,0);c.quadraticCurveTo(a/2,14+cv*12,a,ry-cv*6);c.stroke();if(op>.12){c.beginPath();c.ellipse(0,12+op*14,a*.35,op*22,0,0,TAU);c.fill()}}
 else if(type==='ring'){c.lineWidth=9;c.beginPath();c.ellipse(sk*12,-cv*8,w*.13*(.7+op*.8),8+op*30,sk*.3,0,TAU);c.stroke()}
 else if(type==='wave'){c.lineWidth=8;if(op>.08){mouthShape(c,w,ly,ry,cx,up,op);c.fill()}else{c.beginPath();for(let i=0;i<=24;i++){const u=i/24,x=-w/2+u*w,y=Math.sin(u*TAU*2)*6+(1-(2*u-1)**2)*up*.5+(u-.5)*sk*20;i?c.lineTo(x,y):c.moveTo(x,y)}c.stroke()}}
 else if(type==='pixel'){const n=7,b=Math.round(w/n),rows=1+Math.round(op*3);for(let i=0;i<n;i++){const u=(i+.5)/n,y=Math.round(((1-(2*u-1)**2)*up*.8+(u-.5)*sk*24)/b)*b;for(let j=0;j<rows;j++)c.fillRect(-w/2+i*b+1,y+j*b-b/2+1,b-2,b-2)}}
 else if(type==='equalizer'){const n=7,b=w/n;for(let i=0;i<n;i++){const u=(i+.5)/n,yc=(1-(2*u-1)**2)*up*.6+(u-.5)*sk*24,hh=8+op*64*(.35+.65*Math.abs(Math.sin(i*1.9+t*9)));rr(c,-w/2+i*b+2,yc-hh/2,b-4,hh,4);c.fill()}}
 else{const lw=type==='arc'?12:type==='tiny'?7:9,o=type==='open'?Math.max(op,.18):type==='teeth'?Math.max(op,.3):op;
  if(o<.06){c.lineWidth=lw;c.beginPath();c.moveTo(-w/2,ly);c.quadraticCurveTo(cx,up,w/2,ry);c.stroke()}
  else{mouthShape(c,w,ly,ry,cx,up,o);c.fill();c.lineWidth=lw*.6;c.stroke();
   if(type==='teeth'){c.save();mouthShape(c,w,ly,ry,cx,up,o);c.clip();c.fillStyle=hl;c.fillRect(-w,Math.min(ly,ry,up*.5)-12,w*2,up*.28+16);c.restore()}}
  if(type==='fang'){c.fillStyle=hl;for(const s of [-1,1]){const x=s*w*.2,y=up*.5*(1-(2*x/w)**2)+(x/w)*sk*20;c.beginPath();c.moveTo(x-6,y);c.lineTo(x+6,y);c.lineTo(x,y+14);c.closePath();c.fill()}}}
 c.restore()}

function drawCheeks(c,R,P){const pt=R.parts,L=R.layout,type=pt.cheeks;if(type==='none')return;
 const mark=['dots','rings','stripes','whiskers'].includes(type),a=clamp(mark?.55+P.blush*.45+L.blushBase*.2:P.blush+L.blushBase,0,1);if(a<.02&&type!=='smudge')return;
 const {h}=eyeDims(R,NEUTRAL),k=L.cheekScale;c.fillStyle=R.palette.blush;c.strokeStyle=R.palette.blush;c.lineCap='round';
 for(const s of [-1,1]){const x=L.eyeX+s*(L.spacing+(L.mono?70:16)+L.cheekX),y=L.eyeY+h/2+(L.mono?40:26)+L.cheekY;c.globalAlpha=a*.85;c.save();c.translate(x,y);c.scale(k*s,k);
  if(type==='blush'){c.beginPath();c.ellipse(0,0,30,15,0,0,TAU);c.fill()}
  else if(type==='smudge'){if(a>=.02){c.beginPath();c.ellipse(0,0,30,15,0,0,TAU);c.fill()}
   if(s<0){c.globalAlpha=.7;c.fillStyle='#3b3433';c.beginPath();c.moveTo(-24,2);c.bezierCurveTo(-22,-14,4,-16,30,-12);c.lineTo(12,-5);c.lineTo(32,1);c.lineTo(10,4);c.lineTo(22,12);c.bezierCurveTo(2,14,-22,16,-24,2);c.fill()}}
  else if(type==='lines'){c.lineWidth=5;for(let i=-1;i<=1;i++){c.beginPath();c.moveTo(i*14-5,8);c.lineTo(i*14+5,-8);c.stroke()}}
  else if(type==='dots'){for(const [dx,dy] of [[-12,-4],[4,-8],[14,4],[-2,8]]){c.beginPath();c.arc(dx,dy,3.5,0,TAU);c.fill()}}
  else if(type==='rings'){c.lineWidth=5;c.beginPath();c.arc(0,0,16,0,TAU);c.stroke()}
  else if(type==='stripes'){for(const dy of [-7,7]){rr(c,-24,dy-4,48,8,4);c.fill()}}
  else if(type==='whiskers'){c.strokeStyle=R.palette.feature;c.lineWidth=4;for(const d of [-1,0,1]){c.beginPath();c.moveTo(4,d*9);c.lineTo(52,d*16-4);c.stroke()}}
  c.restore()}
 c.globalAlpha=1}

function feather(c,m,col,quill){c.fillStyle=col;c.beginPath();c.moveTo(m*.12,-m*1.1);
 c.bezierCurveTo(m*.6,-m*.95,m*.72,-m*.4,m*.6,-m*.12);c.lineTo(m*.3,-m*.12);c.lineTo(m*.58,m*.06);c.bezierCurveTo(m*.55,m*.4,m*.3,m*.62,0,m*.72);
 c.bezierCurveTo(-m*.3,m*.6,-m*.5,m*.45,-m*.52,m*.24);c.lineTo(-m*.24,m*.2);c.lineTo(-m*.56,m*.02);c.bezierCurveTo(-m*.62,-m*.5,-m*.3,-m*.95,m*.12,-m*1.1);c.fill();
 c.strokeStyle=quill;c.lineWidth=m*.09;c.beginPath();c.moveTo(m*.1,-m*.7);c.quadraticCurveTo(m*.04,0,0,m*.7);c.stroke();
 c.strokeStyle=col;c.lineWidth=m*.13;c.beginPath();c.moveTo(0,m*.7);c.lineTo(-m*.1,m*1.15);c.stroke()}
function drawOrbit(c,R,P,t){const L=R.layout,{h}=eyeDims(R,NEUTRAL),m=P._orbit,cy=Math.max(L.eyeY-h/2-100,-190),spin=t*(m==='fast'?2.4:m==='spiral'?1.6:m==='dim'?.25:.6);
 c.fillStyle=R.palette.fx;c.globalAlpha=m==='dim'?.35:1;c.beginPath();
 for(let i=0;i<5;i++){const a=spin+i*TAU/5,k=m==='scatter'?1.45+.1*Math.sin(t*9+i):m==='spiral'?.55+.45*Math.sin(t*3+i*.8):1,x=L.eyeX+Math.cos(a)*190*k,y=cy+Math.sin(a)*28*k,s=(m==='fast'?12:9)+4*Math.sin(a);
  for(let j=0;j<8;j++){const r=j%2?s*.32:s,b=j*TAU/8;j?c.lineTo(x+Math.cos(b)*r,y+Math.sin(b)*r):c.moveTo(x+r,y)}c.closePath()}
 c.fill();c.globalAlpha=1}
function drawRunes(c,R,P,t){const L=R.layout,m=P._runes,x=Math.min(L.spacing+120,195),flare=m==='flare',s=flare?21:16;
 const at=[[-x,L.eyeY-70],[x,L.eyeY-70],[-x,L.mouthY+30],[x,L.mouthY+30]];
 c.strokeStyle=m==='red'?'#ff4a3d':R.palette.fx;c.lineWidth=flare?5:4;c.lineCap='round';c.lineJoin='round';
 c.globalAlpha=m==='bright'?.6+.35*Math.sin(t*4):flare?1:m==='red'?.9:m==='faint'?.2:.45;c.beginPath();
 at.forEach(([ax,ay],i)=>{const y=ay+6*Math.sin(t*1.3+i*1.7)+(m==='faint'?8:0),M=(dx,dy)=>c.moveTo(ax+dx*s,y+dy*s),N=(dx,dy)=>c.lineTo(ax+dx*s,y+dy*s);
  if(i===0){M(0,-1);N(0,1);M(0,-.3);N(.7,-.9)}
  else if(i===1){M(0,-1);N(.6,0);N(0,1);N(-.6,0);c.closePath()}
  else if(i===2){M(0,1);N(0,-1);M(-.6,-.4);N(0,-1);N(.6,-.4)}
  else{M(0,1);N(0,-1);M(-.6,-1);N(0,-.3);N(.6,-1)}});
 c.stroke();c.globalAlpha=1}
function drawAntenna(c,R,P,t){const L=R.layout,{h}=eyeDims(R,NEUTRAL),mode=P._antenna,droop=mode==='droop',bx=L.eyeX,by=L.eyeY-h/2-30,len=70,lean=droop?1.9:.12*Math.sin(t*1.7),tx=bx+Math.sin(lean)*len,ty=by-Math.cos(lean)*len,col=R.palette.fx;
 c.lineCap='round';c.strokeStyle=R.palette.feature;c.lineWidth=6;c.beginPath();c.moveTo(bx,by);c.quadraticCurveTo(bx,by-len*.55,tx,ty);c.stroke();
 c.fillStyle=col;c.strokeStyle=col;
 if(mode==='pulse'){c.globalAlpha=.25+.25*Math.sin(t*5);c.beginPath();c.arc(tx,ty,22,0,TAU);c.fill()}
 if(mode==='spark'){c.lineWidth=4;c.beginPath();for(let i=0;i<6;i++){if(Math.sin(t*14+i*2.1)<0)continue;const a=i*TAU/6+.3;c.moveTo(tx+Math.cos(a)*17,ty+Math.sin(a)*17);c.lineTo(tx+Math.cos(a)*28,ty+Math.sin(a)*28)}c.stroke()}
 c.globalAlpha=droop?.55:1;c.beginPath();c.arc(tx,ty,11,0,TAU);c.fill();c.globalAlpha=1}
function drawNose(c,R){const t=R.parts.nose;if(!t||t==='none')return;const L=R.layout,{h}=eyeDims(R,NEUTRAL),x=L.mouthX,y=(L.eyeY+h/2+L.mouthY-10)/2+L.noseY,col=R.palette.nose,s=L.noseScale;
 c.fillStyle=col;c.beginPath();
 if(t==='button')c.ellipse(x,y,13*s,10*s,0,0,TAU);
 else if(t==='bulb')c.ellipse(x,y,40*s,32*s,0,0,TAU);
 else if(t==='snout')c.ellipse(x,y,30*s,21*s,0,0,TAU);
 else if(t==='profile'){c.moveTo(x-28*s,y-80*s);c.lineTo(x-12*s,y-80*s);c.lineTo(x+34*s,y+6*s);c.bezierCurveTo(x+40*s,y+18*s,x+28*s,y+25*s,x+14*s,y+22*s);c.bezierCurveTo(x+2*s,y+30*s,x-24*s,y+28*s,x-22*s,y+8*s);c.closePath()}
 else{c.moveTo(x-16*s,y-10*s);c.quadraticCurveTo(x,y-16*s,x+16*s,y-10*s);c.quadraticCurveTo(x+4*s,y+16*s,x,y+16*s);c.quadraticCurveTo(x-4*s,y+16*s,x-16*s,y-10*s)}
 c.fill();
 if(t==='profile'){c.strokeStyle=shade(col,.68);c.lineWidth=5*s;c.lineCap='round';c.lineJoin='round';c.beginPath();c.moveTo(x-12*s,y-80*s);c.lineTo(x+34*s,y+6*s);c.bezierCurveTo(x+40*s,y+18*s,x+28*s,y+25*s,x+14*s,y+22*s);c.moveTo(x-22*s,y+8*s);c.bezierCurveTo(x-24*s,y+24*s,x-10*s,y+27*s,x,y+24*s);c.stroke()}
 if(t==='bulb'){c.strokeStyle=shade(col,.8);c.lineWidth=3*s;c.stroke();c.globalAlpha=.55;c.fillStyle=R.palette.hl;c.beginPath();c.ellipse(x-14*s,y-12*s,9*s,6*s,0,0,TAU);c.fill();c.globalAlpha=1}
 if(t==='snout'){c.fillStyle=shade(col,.6);c.beginPath();c.ellipse(x-10*s,y,5*s,8*s,0,0,TAU);c.ellipse(x+10*s,y,5*s,8*s,0,0,TAU);c.fill()}}
function drawBeard(c,R,over){const t=R.parts.beard;if(!t||t==='none')return;const L=R.layout,mx=L.mouthX,my=L.mouthY,w=L.mono?110:L.spacing+40,col=R.palette.hair;c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';
 if(!over){
  if(t==='full'||t==='wizard'){const d=t==='wizard'?200:100;c.beginPath();c.moveTo(mx-w,my-60);c.bezierCurveTo(mx-w,my+d*.5,mx-w*.45,my+d*.95,mx,my+d);c.bezierCurveTo(mx+w*.45,my+d*.95,mx+w,my+d*.5,mx+w,my-60);c.quadraticCurveTo(mx+w*.55,my-10,mx+30,my-6);c.lineTo(mx-30,my-6);c.quadraticCurveTo(mx-w*.55,my-10,mx-w,my-60);c.closePath();c.fill();
   if(t==='wizard'){c.strokeStyle=shade(col,.78);c.lineWidth=4;c.beginPath();for(const k of [-1,0,1]){c.moveTo(mx+k*26,my+44);c.quadraticCurveTo(mx+k*30,my+110,mx+k*12,my+170)}c.stroke()}}
  else if(t==='goatee'){c.beginPath();c.moveTo(mx-18,my+22);c.quadraticCurveTo(mx,my+16,mx+18,my+22);c.quadraticCurveTo(mx+15,my+50,mx,my+68);c.quadraticCurveTo(mx-15,my+50,mx-18,my+22);c.closePath();c.fill()}
  return}
 if(t==='goatee')return;
 c.beginPath();
 for(const s of [-1,1]){c.moveTo(mx,my-22);
  if(t==='wizard'){c.bezierCurveTo(mx+s*28,my-34,mx+s*64,my-20,mx+s*70,my+26);c.bezierCurveTo(mx+s*50,my,mx+s*24,my-4,mx,my-12)}
  else{c.bezierCurveTo(mx+s*26,my-34,mx+s*56,my-22,mx+s*62,my-2);c.bezierCurveTo(mx+s*44,my-10,mx+s*22,my-6,mx,my-12)}
  c.closePath()}
 c.fill();c.strokeStyle=shade(col,.78);c.lineWidth=3;c.stroke();c.strokeStyle=col;
 if(t==='handlebar'){c.lineWidth=6;c.beginPath();for(const s of [-1,1]){c.moveTo(mx+s*60,my-4);c.quadraticCurveTo(mx+s*80,my-10,mx+s*76,my-28);c.quadraticCurveTo(mx+s*72,my-36,mx+s*64,my-30)}c.stroke()}}
// Where a drop would hang from the nose.
function noseEnd(R){const L=R.layout,{h}=eyeDims(R,NEUTRAL),y=(L.eyeY+h/2+L.mouthY-10)/2+L.noseY,s=L.noseScale;return R.parts.nose==='profile'?[L.mouthX+27*s,y+22*s]:[L.mouthX,y+16*s]}
// Beads on the brow, a drop that hangs off the nose, or streams of it. Hot weather's sweat, and a state's own, make it run.
function drawSweat(c,R,P,t){const type=P._fx==='sweat'?'run':P._sweat;if(!type)return;const L=R.layout,side=L.mono?95:L.spacing+48,{h}=eyeDims(R,NEUTRAL),[tx,ty]=noseEnd(R);c.fillStyle='#6cc4ff';
 if(type==='run'){for(let i=0;i<4;i++){const n=i>>1,s=i%2?1:-1,q=cycle(t,.75,i*.29);c.globalAlpha=Math.min(1,q*8,(1-q)*5);drop(c,L.eyeX+s*side,L.eyeY-h/2-32+Math.round(q*(170+n*22)),10-n)}c.globalAlpha=1}
 else{drop(c,L.eyeX-side+14,L.eyeY-h/2-24+Math.round(cycle(t,.2)*8),10);drop(c,L.eyeX-side+6,L.eyeY+h/2+26,8);drop(c,L.eyeX+side-14,L.eyeY-h/2-32,9)}
 if(type==='beads')return;
 const q=cycle(t,type==='run'?.9:.25),fall=q<.85?0:(q-.85)/.15,r=Math.round(Math.min(1,.3+q*2)*24)/2;
 c.globalAlpha=1-fall*.7;drop(c,tx,ty+r+Math.round(fall*fall*130),r);c.globalAlpha=1}
function fxAnchor(R){const L=R.layout,{h}=eyeDims(R,NEUTRAL);return [L.eyeX+(L.mono?125:L.spacing+70),L.eyeY-h/2-70]}
function drawFx(c,R,P,t){const fx=P._fx;if(!fx)return;const L=R.layout,col=R.palette.fx,{h}=eyeDims(R,NEUTRAL),[ax,ay]=fxAnchor(R);
 c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';c.textAlign='center';
 if(fx==='feathers'){for(let i=0;i<7;i++){const p=(t*(.3+i%3*.05)+i*.381)%1,s=i%2?1:-1,out=Math.min(1,p*5),x=L.eyeX+s*(L.mono?150:L.spacing+50+out*(24+i%3*14))+Math.sin(p*9+i)*12,y=L.eyeY-95-i%3*22-out*18+p*p*250+p*60;
  c.save();c.globalAlpha=Math.min(1,p*12,(1-p)*3);c.translate(x,y);c.rotate(s*.7+Math.sin(p*9+i+.8)*.75);feather(c,17+i%3*4,col,shade(R.palette.bg,.8));c.restore()}c.globalAlpha=1}
 else if(fx==='steam'){c.fillStyle='#dfe5ec';for(let i=0;i<6;i++){const s=i%2?1:-1,p=(t*.8+i/6)%1;c.globalAlpha=.75*(1-p)*Math.min(1,p*6);c.beginPath();c.arc(L.eyeX+s*((L.mono?70:L.spacing+30)+p*34),L.eyeY-h/2-24-p*96,9+p*15,0,TAU);c.fill()}c.globalAlpha=1}
 else if(fx==='fireworks'){const cols=[col,R.palette.blush,R.palette.eye],fy=Math.max(ay,-135),at=[[L.eyeX-(L.mono?120:L.spacing+60),fy+10],[L.eyeX+20,fy-25],[ax+10,fy+40]];c.lineWidth=4;
  for(let i=0;i<3;i++){const p=(t*.6+i/3)%1,r=14+56*(1-(1-p)*(1-p)),[x,y]=at[i];c.globalAlpha=Math.min(1,(1-p)*2.5);c.strokeStyle=cols[i];c.beginPath();
   for(let j=0;j<8;j++){const a=j*TAU/8+i;c.moveTo(x+Math.cos(a)*r*.55,y+Math.sin(a)*r*.55);c.lineTo(x+Math.cos(a)*r,y+Math.sin(a)*r)}c.stroke()}c.globalAlpha=1}
 else if(fx==='sparkle'){[[ax,ay],[2*L.eyeX-ax-6,ay+36],[ax+26,ay+150]].forEach(([x,y],i)=>star(c,x,y,8+7*(.5+.5*Math.sin(t*4+i*2))))}
 else if(fx==='hearts'){for(let i=0;i<3;i++){const p=(t*.5+i/3)%1;c.globalAlpha=1-p;heart(c,ax-14+i*16+Math.sin(p*TAU+i)*10,ay+50-p*90,24)}c.globalAlpha=1}
 else if(fx==='tear'){const p=(t*.7)%1,x=L.eyeX+(L.mono?-40:-L.spacing+16);c.fillStyle='#6cc4ff';c.globalAlpha=1-p*.6;drop(c,x,L.eyeY+h/2+10+p*90,9);c.globalAlpha=1}
 else if(fx==='sweat'){if(R.parts.flair!=='sweat'){c.fillStyle='#6cc4ff';drop(c,ax+6,ay+40+((t*.4)%1)*22,12)}}
 else if(fx==='anger'){const s=1+.12*Math.sin(t*8);c.save();c.translate(ax,ay);c.scale(s,s);c.strokeStyle='#ff4d4d';c.lineWidth=7;for(let q=0;q<4;q++){c.rotate(Math.PI/2);c.beginPath();c.arc(14,14,10,Math.PI,Math.PI*1.5);c.stroke()}c.restore()}
 else if(fx==='exclaim'){c.font='700 72px "Chakra Petch",sans-serif';c.fillText('!',ax,ay+26)}
 else if(fx==='question'){c.save();c.translate(ax,ay+Math.sin(t*3)*6);c.rotate(.15*Math.sin(t*2));c.font='700 68px "Chakra Petch",sans-serif';c.fillText('?',0,24);c.restore()}
 else if(fx==='zzz'){for(let i=0;i<3;i++){const p=(t*.35+i/3)%1;c.globalAlpha=1-p;c.font=`700 ${18+p*24}px "Chakra Petch",sans-serif`;c.fillText('z',ax-20+p*50,ay+40-p*80)}c.globalAlpha=1}
 else if(fx==='dots'){for(let i=0;i<3;i++){c.globalAlpha=.25+.75*(.5+.5*Math.sin(t*5-i*.9));c.beginPath();c.arc(ax-30+i*22,ay+20,7,0,TAU);c.fill()}c.globalAlpha=1}}

function drawOverlay(c,R,P){const L=R.layout,pt=R.parts,{h,es}=eyeDims(R,P),{h:h0}=eyeDims(R,NEUTRAL),mag='#ff3df2',[fx,fy]=fxAnchor(R),sides=L.mono?[0]:[-1,1];
 const pts=[['face',0,0],['fx',fx,fy]];if(pt.mouth!=='none')pts.push(['mouth',L.mouthX,L.mouthY]);
 sides.forEach(s=>{const n=s<0?'.L':s>0?'.R':'',ex=L.eyeX+s*L.spacing;pts.push(['eye'+n,ex,L.eyeY]);if(pt.brow!=='none')pts.push(['brow'+n,ex-s*L.browX,L.eyeY-h/2-L.browGap*es+P.browY]);
  if(pt.cheeks!=='none'&&s)pts.push(['cheek'+n,L.eyeX+s*(L.spacing+16+L.cheekX),L.eyeY+h0/2+26+L.cheekY])});
 c.save();c.lineWidth=1.5;c.strokeStyle=mag;c.fillStyle=mag;c.font='600 14px Inter,sans-serif';c.textAlign='left';
 c.setLineDash([6,5]);sides.forEach(s=>c.strokeRect(L.eyeX+s*L.spacing-100,L.eyeY-h/2-L.browGap*es-50,200,h+L.browGap*es+80));if(pt.mouth!=='none')c.strokeRect(L.mouthX-110*L.mouthScale,L.mouthY-50*L.mouthScale,220*L.mouthScale,100*L.mouthScale);c.setLineDash([]);
 for(const [n,x,y] of pts){c.beginPath();c.moveTo(x-9,y);c.lineTo(x+9,y);c.moveTo(x,y-9);c.lineTo(x,y+9);c.stroke();c.fillText(n,x+8,y-8)}
 c.restore()}

/* ---------- sky ---------- */
// The weather to draw: {day, sun (0 at sunrise or sunset, 1 at the next), clouds, wind, fog, rain, snow (0 to 1), storm, temperature, unit}.
// The character's weather parts decide how each piece looks; a part that is 'none' is never drawn.
// Positions move in whole pixels, so the device redraws little between frames.
const cycle=(t,hz,o=0)=>{const a=t*hz+o;return a-Math.floor(a)};
const inkOn=hex=>{const n=parseInt(hex.slice(1),16);return (n>>16)*299+(n>>8&255)*587+(n&255)*114>140000?'#000000':'#ffffff'};
const mix=(a,b,k)=>'#'+[1,3,5].map(i=>Math.round(parseInt(a.slice(i,i+2),16)*(1-k)+parseInt(b.slice(i,i+2),16)*k).toString(16).padStart(2,'0')).join('');
const cloudCount=sky=>sky.clouds<.15?0:sky.clouds<.45?1:sky.clouds<.75?2:3;
function skyText(c,text,x,y,size,col){c.font=`700 ${size}px "Chakra Petch",sans-serif`;c.fontKerning='none';c.textAlign='left';c.fillStyle=col;
 for(const ch of text){c.fillText(ch,x,y);x+=c.measureText(ch).width}}
const skyTextWidth=(c,text,size)=>{c.font=`700 ${size}px "Chakra Petch",sans-serif`;let w=0;for(const ch of text)w+=c.measureText(ch).width;return w};
function drawCloud(c,type,x,y,w,col){c.fillStyle=col;
 if(type==='puffy'){for(const [dx,dy,r] of [[-.28,.02,.24],[0,-.1,.32],[.27,.03,.22]]){c.beginPath();c.arc(x+dx*w,y+dy*w,r*w,0,TAU);c.fill()}c.fillRect(x-.28*w,y-.02*w,.55*w,.24*w)}
 else if(type==='pill'){rr(c,x-.5*w,y-.06*w,w,.26*w,.13*w);c.fill();rr(c,x-.26*w,y-.26*w,.56*w,.24*w,.12*w);c.fill()}
 else{const b=Math.round(w/8),l=Math.round(x)-4*b,t=Math.round(y)-2*b;for(const [r,a,e] of [[0,2,5],[1,1,7],[2,0,8]])c.fillRect(l+a*b,t+r*b,(e-a)*b,b)}}
// The moon in its phase, at x, y. Waxing, it is lit on the right north of the equator and on the left south of it.
function drawMoon(c,style,x,y,r,sky,pal){const waxing=sky.phase<.5,side=waxing!==!!sky.south?1:-1,bulge=4/3*Math.cos(TAU*(waxing?sky.phase:1-sky.phase))*r;
 const lit=()=>{c.beginPath();c.moveTo(0,-r);c.ellipse(0,0,r,r,0,-Math.PI/2,Math.PI/2);c.bezierCurveTo(bulge,r,bulge,-r,0,-r)};
 c.save();c.translate(x,y);c.scale(side,1);
 if(style!=='crescent'){c.fillStyle=mix(pal.bg,pal.moon,.25);c.beginPath();c.arc(0,0,r,0,TAU);c.fill()}
 lit();c.fillStyle=pal.moon;c.fill();
 if(style!=='crescent'){lit();c.clip();c.fillStyle=shade(pal.moon,.8);for(const [dx,dy,k] of [[-.3,-.25,.22],[.25,.15,.16],[-.1,.4,.12]]){c.beginPath();c.arc(dx*side*r,dy*r,k*r,0,TAU);c.fill()}}
 c.restore()}
function drawSky(c,R,sky,t){const pt=R.parts,L=R.layout,pal=R.palette,s=L.skyScale,top=-240+L.skyY,u=clamp(sky.sun,0,1);
 // One kind of rain or snow at a time, and no fog with either or in a strong wind, so a busy sky fits on the device's canvas.
 const rain=sky.rain>sky.snow?sky.rain:0,snow=rain?0:sky.snow,fog=rain||snow||sky.wind>=1/3?0:sky.fog,wet=rain>0||snow>0;
 // a place on the arc the sun and moon follow, 0 where they rise and 1 where they set
 const along=k=>[Math.round(-L.skySpan+2*L.skySpan*k),Math.round(top-L.skyArc*Math.sin(Math.PI*k))],[ox,oy]=along(u),or=30*s;
 // the real moon goes where it is; without its phase, it takes the sun's path at night
 const realMoon=(sky.phase??-1)>=0,moonAt=realMoon?sky.moon:sky.day?-1:sky.sun,[mx,my]=along(clamp(moonAt,0,1));
 const clear=sky.clouds<.85&&!wet,orb=clear&&sky.day?pt.sun:'none',moon=clear&&moonAt>=0&&moonAt<=1?pt.moon:'none',n=pt.cloud==='none'?0:Math.min(wet||fog>0?2:3,cloudCount(sky));
 const cloudCol=sky.storm?shade(pal.cloud,.62):rain>.5||snow>.5?shade(pal.cloud,.82):pal.cloud;
 const speed=6+30*sky.wind,drift=Math.floor(t*speed),clouds=[];
 for(let i=0;i<n;i++){const w=150*s*[1,.8,.64][i];clouds.push([-240-w/2+([300,150,430][i]+drift)%(480+w),top+[10,-14,28][i]*s,w])}
 // the temperature goes in the cloud nearest the middle
 const middle=clouds.reduce((m,cl)=>!m||Math.abs(cl[0])<Math.abs(m[0])?cl:m,null);
 // the sun or the moon
 if(sky.day&&orb==='glow'){c.fillStyle=pal.sun;c.globalAlpha=.25;c.beginPath();c.arc(ox,oy,or*1.5,0,TAU);c.fill();c.globalAlpha=1}
 if(sky.day&&orb!=='none'){c.fillStyle=pal.sun;c.beginPath();c.arc(ox,oy,orb==='rays'?or*.78:or,0,TAU);c.fill();
  if(orb==='rays'){const spin=Math.floor(t*2)/2*.3;
   for(let i=0;i<8;i++){const a=spin+i*TAU/8;c.beginPath();c.moveTo(ox+Math.cos(a)*or*1.5,oy+Math.sin(a)*or*1.5);
    for(const b of [a+.14,a-.14])c.lineTo(ox+Math.cos(b)*or*1.02,oy+Math.sin(b)*or*1.02);c.fill()}}}
 // the moon, in front of the sun, and by day half faded into the sky
 if(moon!=='none'){const r=or*.9;
  if(realMoon)drawMoon(c,moon,mx,my,r,sky,sky.day?{...pal,moon:mix(pal.bg,pal.moon,.5)}:pal);
  else{c.fillStyle=pal.moon;c.beginPath();
   if(moon==='crescent'){c.ellipse(mx,my,r,r,0,-Math.PI/2,Math.PI/2);c.quadraticCurveTo(mx+r*.7,my,mx,my-r);c.fill()}
   else{c.arc(mx,my,r,0,TAU);c.fill();c.fillStyle=shade(pal.moon,.8);for(const [dx,dy,k] of [[-.3,-.25,.22],[.25,.15,.16],[-.1,.4,.12]]){c.beginPath();c.arc(mx+dx*r,my+dy*r,k*r,0,TAU);c.fill()}}}}
 for(const [x,y,w] of clouds)drawCloud(c,pt.cloud,x,y,w,cloudCol);
 // lightning, in two quick flashes every four seconds
 const flash=cycle(t,.25);
 if(sky.storm&&pt.lightning==='bolt'&&(flash<.06||flash>.09&&flash<.13)){const [x,y]=n?[middle[0],middle[1]+.16*middle[2]]:[60*s,top+10*s],k=1.2*s;
  c.fillStyle=pal.sun;c.beginPath();[[0,0],[-14,26],[-2,26],[-12,52],[16,18],[3,18],[12,0]].forEach(([a,b],i)=>c[i?'lineTo':'moveTo'](x+a*k,y+b*k));c.closePath();c.fill()}
 // rain and snow fall under the clouds
 const fall=(k,hz)=>{const q=cycle(t,hz,k*.37),g=(k*.618)%1;if(n){const [x,y,w]=clouds[k%n];return [x+(g-.5)*w*.8,y+.2*w+q*70*s,q]}return [-L.skySpan+g*2*L.skySpan,top+q*70*s,q]};
 if(rain>0&&pt.rain!=='none'){const count=Math.round(3+rain*4);c.fillStyle=c.strokeStyle=pal.weather;c.lineWidth=3*s;c.lineCap='round';
  for(let k=0;k<count;k++){const [x,y]=fall(k,1.1).map(Math.round);
   if(pt.rain==='streaks'){const dx=-(5+8*sky.wind)*s,h=1.5*s;c.beginPath();c.moveTo(x-h,y);c.lineTo(x+h,y);c.lineTo(x+dx+h,y+14*s);c.lineTo(x+dx-h,y+14*s);c.fill()}else drop(c,x,y,4*s)}}
 if(snow>0&&pt.snow!=='none'){const count=Math.round(3+snow*6);c.fillStyle=c.strokeStyle=pal.weather;c.lineWidth=2*s;c.lineCap='round';
  for(let k=0;k<count;k++){let [x,y]=fall(k,.25);x=Math.round(x+Math.sin(Math.floor(t*8)/8*1.3+k)*8*s);y=Math.round(y);
   if(pt.snow==='dots'){c.beginPath();c.arc(x,y,3.5*s,0,TAU);c.fill()}
   else for(let j=0;j<3;j++){const a=j*Math.PI/3+k,ux=Math.cos(a)*8*s,uy=Math.sin(a)*8*s,vx=-Math.sin(a)*1.1*s,vy=Math.cos(a)*1.1*s;
    c.beginPath();c.moveTo(x+ux+vx,y+uy+vy);c.lineTo(x-ux+vx,y-uy+vy);c.lineTo(x-ux-vx,y-uy-vy);c.lineTo(x+ux-vx,y+uy-vy);c.fill()}}}
 // gusts sweep across
 if(sky.wind>0&&pt.wind!=='none'){const count=Math.min(pt.wind==='streams'?(wet||n>=2?1:2):3,1+Math.floor(sky.wind*2.5)),len=120*s,go=Math.floor(t*(140+80*sky.wind));
  c.strokeStyle=pal.weather;c.lineWidth=4*s;c.lineCap='round';c.lineJoin='round';c.globalAlpha=.75;
  for(let k=0;k<count;k++){const x=-240-len+(k*211+go)%(480+len),y=top+[30,-6,54][k]*s;c.beginPath();
   if(pt.wind==='streams'){c.moveTo(x,y);c.bezierCurveTo(x+len*.3,y-10*s,x+len*.6,y+10*s,x+len*.85,y);c.ellipse(x+len*.85,y-9*s,9*s,9*s,0,Math.PI/2,Math.PI/2+1.6*Math.PI)}
   else for(let d=0;d<3;d++){c.moveTo(x+d*22*s,y+(d-1)*9*s);c.lineTo(x+d*22*s+len*.45,y+(d-1)*9*s)}
   c.stroke()}
  c.globalAlpha=1}
 // fog lies along the bottom, under the face
 if(fog>0&&pt.fog!=='none'){const a=.3+.45*fog;c.fillStyle=pal.weather;
  if(pt.fog==='haze')for(let k=0;k<3;k++){c.globalAlpha=a*(.25+k*.15);c.fillRect(-240,240-(84-k*28)*s,480,(84-k*28)*s)}
  else for(let k=0;k<3;k++){const w=[380,300,420][k]*s,x=Math.round(-w/2+Math.sin(Math.floor(t*4)/4*.4+k*2)*14);c.globalAlpha=a;rr(c,x,240-(78-k*24)*s,w,14*s,7*s);c.fill()}
  c.globalAlpha=1}
 // the temperature
 if(pt.readout!=='none'){const text=`${Math.round(sky.temperature)}°`;let place=pt.readout;
  let host=null;
  const round=moon!=='none'&&moon!=='crescent'&&(!realMoon||Math.abs(sky.phase-.5)<.2);
  if(place==='in_icon'){if(sky.clouds<.6&&(orb!=='none'||round))host=orb!=='none'?[ox,oy,pal.sun]:[mx,my,pal.moon];else if(n)host=[middle[0],middle[1]+.04*middle[2],cloudCol];else place='corner'}
  if(host){const size=22*s,w=skyTextWidth(c,text,size);skyText(c,text,host[0]-w/2,host[1]+size*.36,size,inkOn(host[2]))}
  else if(place==='corner'){const w=skyTextWidth(c,text,26);skyText(c,text,222-w,-200,26,inkOn(pal.bg))}
  else if(place==='thermometer'){const f=sky.unit==='C'?sky.temperature*9/5+32:sky.temperature,level=clamp(f/100,0,1),col=mix('#4aa3ff','#ff5a4a',level),x=212,y=-222,h=80*s;
   c.fillStyle=pal.weather;c.globalAlpha=.35;rr(c,x-8*s,y,16*s,h,8*s);c.fill();c.globalAlpha=1;
   c.fillStyle=col;const m=(h-8*s)*level+4*s;c.fillRect(x-4*s,y+h-m,8*s,m);c.beginPath();c.arc(x,y+h+6*s,11*s,0,TAU);c.fill();
   const w=skyTextWidth(c,text,24);skyText(c,text,x-18*s-w,y+h*.5+9,24,inkOn(pal.bg))}}}

function drawFace(c,S,R,P,t,o={}){const pal=R.palette,L=R.layout,pt=R.parts;
 c.save();c.setTransform(1,0,0,1,0,0);c.scale(S/480,S/480);
 c.fillStyle=pal.bg;c.fillRect(0,0,480,480);c.translate(240,240);if(o.view){c.scale(o.view.z,o.view.z);c.translate(-o.view.x,-o.view.y)}c.rotate(L.rotation*Math.PI/180);
 if(pt.plate==='round'){c.fillStyle=pal.plate;c.beginPath();c.arc(0,0,226,0,TAU);c.fill()}
 if(o.sky){c.save();c.rotate(-L.rotation*Math.PI/180);drawSky(c,R,o.sky,t);c.restore()}
 if(o.overlay){c.save();c.strokeStyle='#ff3df2';c.globalAlpha=.5;c.setLineDash([3,6]);c.beginPath();c.moveTo(-240,0);c.lineTo(240,0);c.moveTo(0,-240);c.lineTo(0,240);c.stroke();c.restore()}
 if(pt.plate==='loader')drawCage(c,pal,t);
 c.save();c.translate(L.faceX+P.headX,L.faceY+P.headY);c.rotate(P.headRot*Math.PI/180);c.scale(L.faceScale,L.faceScale);
 if(pt.plate==='visor'){const hw=L.spacing+125;c.fillStyle=pal.plate;rr(c,L.eyeX-hw,L.eyeY-100,2*hw,200,100);c.fill()}
 const lidC=pt.plate==='none'?pal.bg:pal.plate,mouthBg=pt.plate==='round'||pt.plate==='loader'?pal.plate:pal.bg;
 if(pt.plate==='loader')drawOperator(c,R,P);
 if(pt.flair==='antenna')drawAntenna(c,R,P,t);
 if(pt.flair==='runes'||pt.flair==='arcane')drawRunes(c,R,P,t);
 if(pt.flair==='orbit'||pt.flair==='arcane')drawOrbit(c,R,P,t);
 drawCheeks(c,R,P);
 for(const s of (L.mono?[0]:[-1,1]))drawEye(c,R,P,s,lidC,t);
 drawBeard(c,R,false);drawMouth(c,R,P,mouthBg,t);drawBeard(c,R,true);drawNose(c,R);if(pt.flair==='sweat')drawSweat(c,R,P,t);drawFx(c,R,P,t);
 if(o.overlay)drawOverlay(c,R,P);
 c.restore();
 if(P._glitch){c.setTransform(1,0,0,1,0,0);c.scale(S/480,S/480);c.fillStyle=pal.eye;for(let i=0;i<5;i++){c.globalAlpha=.18+Math.random()*.2;c.fillRect(0,Math.random()*480,480,3+Math.random()*9)}c.globalAlpha=1}
 c.restore()}

/* ---------- targets, motion, gestures ---------- */
function targetsFor(name,inten,R){const S=ST[name]||ST.neutral,eff=clamp(inten*R.personality.expressiveness,0,1.25),T={...NEUTRAL};
 for(const k in S.t)T[k]=NEUTRAL[k]+(S.t[k]-NEUTRAL[k])*eff;
 T._glyph=S.gl&&inten>=S.gl[1]?S.gl[0]:null;T._fx=S.fx&&inten>=S.fx[1]?S.fx[0]:null;const F=FLAIR[R.parts.flair];if(F&&inten>=(F[name]??2))T._fx=R.parts.flair;T._antenna=inten>=.4?ANTENNA[name]??null:null;T._orbit=inten>=.4?ORBIT[name]??null:null;T._runes=inten>=.4?RUNES[name]??null:null;T._sweat=inten>=.4?SWEAT[name]??null:null;T._eff=eff;return T}
// A weather reaction's movement: a sway is slow and small, so a windy day is calm to watch. lib/face/motion.cpp has the same.
const WEATHER_SWAY=['sway',3,.25];
function weatherMotion(type){return type==='sway'?WEATHER_SWAY:Object.values(ST).find(x=>x.m&&x.m[0]===type)?.m??null}
function applyMotion(P,m,eff,energy,t){if(!m)return;const [type,amp,f]=m,A=amp*eff*energy;
 if(type==='bob')P.headY+=Math.sin(t*f*TAU)*A;
 else if(type==='bounce')P.headY-=Math.abs(Math.sin(t*f*Math.PI))*A;
 else if(type==='sway'){P.headRot+=Math.sin(t*f*TAU)*A*.6;P.headX+=Math.sin(t*f*TAU)*A}
 else if(type==='tremble')P.headX+=(Math.sin(t*f*TAU)+Math.sin(t*f*1.7*TAU))*A*.5;
 else if(type==='scan'){P.gazeX+=Math.sin(t*f*TAU)*A/Math.max(energy,.01)*Math.min(1,energy+.3);P.headX+=Math.sin(t*f*TAU)*2}
 else if(type==='spin')P.headRot+=Math.sin(t*f*TAU)*A;
 else if(type==='glitch'){if(Math.sin(t*7.3)+Math.sin(t*3.1)>1.3){P.headX+=(Math.random()-.5)*A*4;P._glitch=true}}}
const env=(p,a=.2)=>{const s=x=>x*x*(3-2*x);return p<a?s(p/a):p>1-a?s((1-p)/a):1};
function applyGesture(P,g,p){const e=env(p),bell=Math.sin(p*Math.PI);
 switch(g){
 case 'nod':P.headY+=Math.sin(p*TAU*2)*12*(1-p);break;
 case 'shake':P.headX+=Math.sin(p*TAU*3)*16*(1-p);break;
 case 'bounce':P.headY-=bell*26;break;
 case 'wink':P.winkL=bell;break;
 case 'blink':P.blink=Math.max(P.blink||0,bell);break;
 case 'startle':{const k=p<.15?p/.15:1-(p-.15)/.85;P.eyeSY+=.25*k;P.eyeSX+=.08*k;P.browY-=22*k;P.pupilScale-=.3*k;P.headY-=10*k;break}
 case 'glance_left':P.gazeX+=(-.9-P.gazeX)*e;break;
 case 'glance_right':P.gazeX+=(.9-P.gazeX)*e;break;
 case 'eyeroll':{const a=Math.PI*(1-p);P.gazeX+=(Math.cos(a)*.85-P.gazeX)*e;P.gazeY+=(-Math.sin(a)*.85-P.gazeY)*e;P.lidTop+=.15*e;break}
 case 'sigh':P.lidTop+=.3*bell;P.headY+=8*bell;P.mouthOpen+=.25*bell;P.browTilt-=6*bell;P.puff=bell;break;
 case 'glitch':P._glitch=true;P.headX+=(Math.random()-.5)*24*(1-p);break}}

/* ---------- caption ---------- */
// Call after drawFace, on the same canvas.
function drawCaption(c,S,R,text){if(!text)return;const size=24,most=420,line=30,n=parseInt(R.palette.bg.slice(1),16);
 c.save();c.setTransform(S/480,0,0,S/480,0,0);c.font=`700 ${size}px "Chakra Petch",sans-serif`;c.fontKerning='none';c.textAlign='left';
 // One letter at a time, as the device does: browsers join pairs such as "fi".
 const wide=t=>t.reduce((sum,ch)=>sum+c.measureText(ch).width,0);const all=[...text];
 // One line if it fits; otherwise whole words on the first while they fit (letters if the first word doesn't), the rest
 // on the second, cut short with an ellipsis if it is still too long. As face.cpp's draw_caption.
 let lines=[all,[]];
 if(wide(all)>most){let end=0;for(let i=0;i<all.length;i++)if(all[i]===' '){if(wide(all.slice(0,i))>most)break;end=i}
  let first=all.slice(0,end);while(!first.length||wide(first)>most){if(!first.length)first=[...all];first.pop()}
  let rest=all.slice(first.length);while(rest.length&&rest[0]===' ')rest.shift();lines=[first,rest]}
 const dots=wide(['…']),cut=wide(lines[1])>most;while(cut&&lines[1].length&&wide(lines[1])+dots>most)lines[1].pop();
 const count=!lines[1].length&&!cut?1:2,w=[wide(lines[0]),wide(lines[1])+(cut?dots:0)],most2=Math.max(w[0],count===2?w[1]:0),top=424-line*(count-1);
 c.fillStyle=R.palette.bg;rr(c,240-most2/2-18,top,most2+36,40+line*(count-1),20);c.fill();
 c.fillStyle=(n>>16)*299+(n>>8&255)*587+(n&255)*114>140000?'#000000':'#ffffff';
 for(let i=0;i<count;i++){const t=i===1&&cut?[...lines[1],'…']:lines[i];let x=240-w[i]/2;for(const ch of t){c.fillText(ch,x,top+28+line*i);x+=c.measureText(ch).width}}c.restore()}

export {loadVocabulary,NEUTRAL,RANGE,ST,ALIAS,GESTURES,EYES,PARTS,PART_NOTE,LAYOUT,PALETTE,PERS,PRESETS,WEATHER,clone,drawFace,drawCaption,targetsFor,applyMotion,weatherMotion,applyGesture,eyeDims,TAU,clamp};
