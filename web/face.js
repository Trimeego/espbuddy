// The Character Lab's face model and drawing code, unchanged from web/reference/character-lab.html.
// The Lab and the image tests both use this file, so tests compare against what the Lab really draws.
const TAU=Math.PI*2,clamp=(v,a,b)=>Math.max(a,Math.min(b,v));

/* ---------- parameter model ---------- */
const NEUTRAL={lidTop:0,lidBot:0,lowArc:0,lidTilt:0,lidAsym:0,pupilScale:1,eyeSX:1,eyeSY:1,gazeX:0,gazeY:0,browY:0,browTilt:0,browCurve:0,browAsym:0,mouthOpen:0,mouthCurve:.15,mouthWidth:1,mouthSkew:0,blush:0,headX:0,headY:0,headRot:0};
const RANGE={lidTop:[0,1,'lids'],lidBot:[0,1,'lids'],lowArc:[0,1,'lids'],lidTilt:[-30,30,'lids'],lidAsym:[-.5,.5,'lids'],pupilScale:[.4,1.6,'pupil'],eyeSX:[.6,1.4,'eye'],eyeSY:[.6,1.4,'eye'],gazeX:[-1,1,'pupil'],gazeY:[-1,1,'pupil'],browY:[-40,40,'brows'],browTilt:[-35,35,'brows'],browCurve:[-1,1,'brows'],browAsym:[-30,30,'brows'],mouthOpen:[0,1,'mouth'],mouthCurve:[-1,1,'mouth'],mouthWidth:[.4,1.6,'mouth'],mouthSkew:[-1,1,'mouth'],blush:[0,1,'cheeks'],headX:[-30,30,'face'],headY:[-30,30,'face'],headRot:[-15,15,'face']};

/* states: g group, a aliases (name or name@intensity), t targets at intensity 1, m motion [type,amp,freq], fx [overlay,threshold], gl [eye glyph,threshold] */
const ST={
neutral:{g:'Baseline',a:['idle','calm','default','rest','normal','ok'],t:{},m:['bob',1.5,.3]},
listening:{g:'Baseline',a:['attentive','ready','hearing','awaiting_input'],t:{eyeSY:1.06,browY:-9,pupilScale:1.08,mouthCurve:.25,headRot:6},m:['bob',2,.6]},
happy:{g:'Positive',a:['joy','glad','pleased','smile','cheerful','content@0.4','success'],t:{lowArc:.5,lidBot:.36,browY:-14,browCurve:.3,mouthCurve:.9,mouthOpen:.25,blush:.35},m:['bounce',6,1.2],fx:['sparkle',.85]},
excited:{g:'Positive',a:['thrilled','hyped','stoked','yay','celebrate','eager@0.6'],t:{eyeSY:1.14,eyeSX:1.05,pupilScale:1.15,browY:-22,browCurve:.3,mouthCurve:1,mouthOpen:.7,blush:.25},m:['bounce',12,2.2],fx:['sparkle',.5]},
love:{g:'Positive',a:['adore','affection','smitten','crush','grateful@0.5','thanks@0.5'],t:{lowArc:.3,lidBot:.2,browY:-10,browCurve:.4,mouthCurve:.8,mouthOpen:.15,blush:.95,pupilScale:1.2},m:['sway',4,.6],gl:['heart',.6],fx:['hearts',.8]},
smug:{g:'Positive',a:['proud','confident','sly','satisfied@0.5','cocky@1'],t:{lidTop:.36,lowArc:.2,lidBot:.15,browAsym:12,browTilt:6,mouthSkew:.7,mouthCurve:.6,gazeX:-.2},m:['sway',2,.4]},
curious:{g:'Engaged',a:['interested','intrigued','hmm','wonder','ooh'],t:{browAsym:14,eyeSY:1.06,pupilScale:1.15,gazeX:-.35,mouthCurve:.1,mouthOpen:.1,mouthWidth:.7,headRot:8},m:['sway',2,.3]},
thinking:{g:'Engaged',a:['pondering','processing','considering','loading','computing'],t:{gazeX:.55,gazeY:-.55,browAsym:10,lidTop:.12,mouthSkew:-.5,mouthCurve:-.05,mouthWidth:.7},m:['bob',2,.3],fx:['dots',.3]},
focused:{g:'Engaged',a:['concentrating','busy','working','running','determined','reading','coding'],t:{lidTop:.24,browTilt:10,browY:8,pupilScale:.9,mouthCurve:0,mouthWidth:.75},m:['scan',.65,.9]},
surprised:{g:'Reactive',a:['startled','wow','amazed','whoa','astonished','shocked@1'],t:{eyeSY:1.18,eyeSX:1.08,pupilScale:.7,browY:-30,browCurve:.4,mouthOpen:.85,mouthWidth:.6,mouthCurve:0},m:['bob',1,.5],fx:['exclaim',.6]},
confused:{g:'Reactive',a:['puzzled','unsure','huh','lost','help','what'],t:{browAsym:18,lidAsym:.15,gazeY:-.2,gazeX:.3,mouthSkew:.6,mouthCurve:-.15,headRot:-6},m:['sway',3,.4],fx:['question',.5]},
skeptical:{g:'Reactive',a:['doubtful','suspicious','unimpressed','unconvinced','side_eye'],t:{lidTop:.3,lidAsym:.25,browAsym:-18,browTilt:8,mouthSkew:-.6,mouthCurve:-.25,mouthWidth:.75,gazeX:-.4},m:['sway',1,.3]},
embarrassed:{g:'Reactive',a:['shy','bashful','flustered','awkward'],t:{lowArc:.3,lidBot:.25,gazeX:-.5,gazeY:.4,browTilt:-12,blush:1,mouthCurve:.3,mouthWidth:.6,mouthSkew:-.3},m:['sway',2,.5],fx:['sweat',.7]},
sad:{g:'Negative',a:['unhappy','down','blue','sorrow','sorry@0.4','disappointed@0.5','failure@0.6','crying@1'],t:{lidTop:.3,lidTilt:-14,browTilt:-18,browY:-4,gazeY:.45,mouthCurve:-.7,mouthOpen:.05,pupilScale:1.1,headY:10},m:['bob',2,.25],fx:['tear',.7]},
angry:{g:'Negative',a:['mad','annoyed@0.35','grumpy@0.45','irritated@0.5','frustrated@0.7','furious@1','rage@1'],t:{lidTop:.32,lidTilt:20,browTilt:26,browY:14,pupilScale:.85,mouthCurve:-.6,mouthOpen:.15,mouthWidth:.9},m:['tremble',2,9],fx:['anger',.75]},
scared:{g:'Negative',a:['afraid','fearful','worried@0.4','anxious@0.4','nervous@0.45','panic@1'],t:{eyeSY:1.12,pupilScale:.6,browTilt:-20,browY:-20,mouthOpen:.35,mouthWidth:.75,mouthCurve:-.4},m:['tremble',3,14],fx:['sweat',.5]},
bored:{g:'Low energy',a:['meh','waiting','uninterested','idle_long'],t:{lidTop:.46,browY:6,gazeX:.5,gazeY:.1,mouthCurve:-.15,mouthWidth:.8,mouthSkew:.3},m:['sway',1,.25]},
sleepy:{g:'Low energy',a:['tired','drowsy','yawn','exhausted@1'],t:{lidTop:.62,lidTilt:-6,browY:6,browTilt:-4,gazeY:.3,mouthOpen:.1,mouthCurve:0},m:['bob',4,.2],fx:['zzz',.8]},
sleeping:{g:'Low energy',a:['asleep','sleep','dormant','standby','off'],t:{lidTop:1,browY:8,mouthOpen:.05,mouthCurve:.05,headY:8},m:['bob',5,.18],fx:['zzz',.2],noBlink:1},
dizzy:{g:'System',a:['overwhelmed','woozy','spinning'],t:{mouthSkew:.5,mouthOpen:.3,mouthCurve:-.2,browAsym:10},m:['spin',8,.8],gl:['spiral',.5]},
error:{g:'System',a:['fault','crashed','broken','exception','failed@1'],t:{browTilt:16,mouthOpen:.2,mouthWidth:.7,mouthCurve:-.5},m:['glitch',6,6],gl:['x',.4]}
};
const ALIAS={};
for(const [k,s] of Object.entries(ST)){ALIAS[k]={state:k};for(const a of s.a){const [n,i]=a.split('@');ALIAS[n]={state:k,intensity:i?+i:undefined}}}

const GESTURES={nod:900,shake:900,bounce:700,wink:450,blink:220,startle:800,glance_left:1100,glance_right:1100,eyeroll:1300,sigh:1400,glitch:700};

/* ---------- parts ---------- */
const EYES={rounded_rect:{w:96,h:128,r:26},tall_oval:{w:84,h:140,r:42},wide_visor:{w:150,h:70,r:35},soft_circle:{w:120,h:120,e:1},almond:{w:124,h:88},anime:{w:112,h:132,e:1},ring:{w:124,h:124,ring:1},heavy_lid:{w:100,h:120,r:24,minLid:.3},square:{w:108,h:108,r:6},diamond:{w:118,h:132},hexagon:{w:124,h:116}};
const PARTS={eye:Object.keys(EYES),pupil:['none','dot','iris','slit','ring'],brow:['none','flat_bar','arched_thin','thick_block','tapered_blade','chevron','pill','brush','maro','dotted'],mouth:['none','line','arc','open','tiny','cat','grille','teeth','fang','wave','pixel','equalizer','ring'],cheeks:['none','blush','lines','dots','rings','stripes','whiskers'],plate:['none','round','visor'],highlight:['on','off']};
const PART_NOTE={eye:'Shape and clip mask for pupil and lids',pupil:'What moves with gaze inside the eye',brow:'Optional. Reads browY, browTilt, browCurve, browAsym',mouth:'Optional. Reads open, curve, width, skew; speech drives open',cheeks:'Optional. Blush and lines appear with the blush param; markings stay on and glow with it',plate:'Optional backing shape; lids take its colour',highlight:'Specular dots on the pupil'};
const LAYOUT=[
 ['Face (whole display)','face',[['faceX',-120,120,1,'X'],['faceY',-120,120,1,'Y'],['faceScale',.5,1.5,.01,'Scale'],['rotation',-180,180,1,'Rotation °']]],
 ['Eyes','eye',[['spacing',40,170,1,'Spacing'],['eyeX',-100,100,1,'X'],['eyeY',-140,100,1,'Y'],['eyeScale',.5,1.8,.01,'Size']]],
 ['Brows','brow',[['browGap',5,80,1,'Gap above eye'],['browX',-40,40,1,'Inward shift'],['browScale',.5,1.6,.01,'Size']]],
 ['Mouth','mouth',[['mouthX',-120,120,1,'X'],['mouthY',20,200,1,'Y'],['mouthScale',.5,1.8,.01,'Size']]],
 ['Cheeks','cheeks',[['cheekX',-60,60,1,'X'],['cheekY',-50,80,1,'Y'],['cheekScale',.5,1.8,.01,'Size'],['blushBase',0,1,.01,'Resting blush']]]];
const PALETTE={bg:'Background',plate:'Plate',eye:'Eye',pupil:'Pupil',iris:'Iris',hl:'Highlight',feature:'Brows / mouth',blush:'Blush',fx:'Effects'};
const PERS={snappiness:[0,1,'How fast it changes'],energy:[0,1.5,'Motion amplitude'],expressiveness:[.5,1.25,'Intensity multiplier'],blinkRate:[0,2,'Blinks per cycle'],restless:[0,1,'Saccades and glances']};

const base=(o)=>({parts:{eye:'rounded_rect',pupil:'none',brow:'flat_bar',mouth:'none',cheeks:'none',plate:'none',highlight:'off',...o.parts},layout:{faceX:0,faceY:0,faceScale:1,rotation:0,spacing:100,eyeX:0,eyeY:-30,eyeScale:1,mono:false,browGap:30,browX:8,browScale:1,mouthX:0,mouthY:120,mouthScale:1,cheekX:0,cheekY:0,cheekScale:1,blushBase:0,...o.layout},palette:{bg:'#0b0d10',plate:'#16191e',eye:'#3ee6c4',pupil:'#0b0d10',iris:'#3a7bd5',hl:'#ffffff',feature:'#3ee6c4',blush:'#ff6b8a',fx:'#ffd166',...o.palette},personality:{snappiness:.6,energy:.7,expressiveness:1,blinkRate:1,restless:.5,...o.personality}});
const PRESETS={
classic_bot:{name:'Classic Bot',blurb:'Eyes and brows only: glowing slabs, the robot-screen default.',...base({layout:{eyeY:10}})},
energetic_sidekick:{name:'Energetic Sidekick',blurb:'Eyes and brows only: tall eyes, big reactions.',...base({parts:{eye:'tall_oval',pupil:'dot',brow:'arched_thin',highlight:'on'},layout:{eyeY:10},palette:{bg:'#11141d',eye:'#ffffff',pupil:'#1b1f2a',feature:'#ffb02e',fx:'#ffb02e'},personality:{snappiness:.85,energy:1.1,expressiveness:1.1,restless:.7}})},
stoic_veteran:{name:'Stoic Veteran',blurb:'Eyes and brows only: heavy lids, hard to impress.',...base({parts:{eye:'heavy_lid',pupil:'dot',brow:'thick_block'},layout:{eyeY:10},palette:{bg:'#121212',eye:'#e8e2d0',pupil:'#2a2622',feature:'#c9b38a',fx:'#c9b38a'},personality:{snappiness:.3,energy:.35,expressiveness:.75,blinkRate:.6,restless:.2}})},
cyber_analyst:{name:'Cyber Analyst',blurb:'Eyes and brows only: almond eyes, slit pupils.',...base({parts:{eye:'almond',pupil:'slit',brow:'tapered_blade'},layout:{eyeY:10},palette:{bg:'#07090f',eye:'#7aa2ff',pupil:'#0a1030',feature:'#7aa2ff',fx:'#ff4fd8'},personality:{snappiness:.9,energy:.5,expressiveness:.9,restless:.85}})},
tactical_visor:{name:'Tactical Visor',blurb:'Wide visor slits behind a dark band.',...base({parts:{eye:'wide_visor',brow:'chevron',mouth:'grille',plate:'visor'},layout:{spacing:110},palette:{bg:'#101215',plate:'#040506',eye:'#ff5a3c',feature:'#ff5a3c',fx:'#ffd166'},personality:{energy:.5}})},
friendly_companion:{name:'Friendly Companion',blurb:'Soft round eyes with irises, warm and light.',...base({parts:{eye:'soft_circle',pupil:'iris',brow:'pill',mouth:'arc',cheeks:'blush',highlight:'on'},layout:{blushBase:.25},palette:{bg:'#fff3e3',plate:'#ffe8cc',eye:'#ffffff',pupil:'#2b2118',iris:'#4a90d9',feature:'#2b2118',blush:'#ff8a8a',fx:'#ff9f1c'},personality:{snappiness:.55,energy:.8}})},
kawaii_pet:{name:'Kawaii Pet',blurb:'Big sparkly anime eyes and a cat mouth.',...base({parts:{eye:'anime',pupil:'iris',brow:'none',mouth:'cat',cheeks:'blush',highlight:'on'},layout:{spacing:105,eyeY:-20,eyeScale:1.1,mouthY:110,blushBase:.45},palette:{bg:'#ffd8e2',eye:'#ffffff',pupil:'#1d1430',iris:'#6b4bd8',feature:'#3a2340',blush:'#ff6f91',fx:'#ff4f8b'},personality:{snappiness:.8,energy:1,expressiveness:1.15}})},
pixel_pal:{name:'Pixel Pal',blurb:'Square LED eyes, maro brows, pixel mouth, status stripes.',...base({parts:{eye:'square',brow:'maro',mouth:'pixel',cheeks:'stripes'},layout:{spacing:95,eyeY:-35,eyeScale:.9,browGap:26},palette:{bg:'#0d1a0f',eye:'#7dff6b',feature:'#7dff6b',blush:'#ffb84d',fx:'#ffe066'},personality:{snappiness:1,energy:.6}})},
alley_cat:{name:'Alley Cat',blurb:'Hex eyes with slits, brush brows, fang and whiskers.',...base({parts:{eye:'hexagon',pupil:'slit',brow:'brush',mouth:'fang',cheeks:'whiskers',highlight:'on'},layout:{eyeY:-25,mouthY:105,cheekY:10},palette:{bg:'#1a1424',eye:'#f6d743',pupil:'#1a1424',feature:'#f0e6ff',blush:'#f0e6ff',fx:'#f6d743'},personality:{snappiness:.75,energy:.7,restless:.8}})},
cyclops:{name:'Cyclops',blurb:'One ring eye on a round plate, grille mouth.',...base({parts:{eye:'ring',pupil:'dot',brow:'flat_bar',mouth:'grille',plate:'round'},layout:{mono:true,eyeY:-40,eyeScale:1.25,mouthY:125},palette:{bg:'#050505',plate:'#141414',eye:'#ffcc00',pupil:'#ffcc00',feature:'#ffcc00',fx:'#ff6a00'},personality:{snappiness:.7,energy:.6,restless:.7}})}
};
const clone=o=>JSON.parse(JSON.stringify(o));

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
function drawMouth(c,R,P,bgC,t){const pt=R.parts,type=pt.mouth;if(type==='none')return;const L=R.layout,col=R.palette.feature,hl=R.palette.hl;
 c.save();c.translate(L.mouthX,L.mouthY);c.scale(L.mouthScale,L.mouthScale);
 const w=120*P.mouthWidth*(type==='tiny'?.45:type==='cat'?.6:1),cv=P.mouthCurve,sk=P.mouthSkew,op=clamp(P.mouthOpen,0,1),ly=-sk*10,ry=sk*10,cx=sk*w*.15,up=cv*42;
 c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';c.lineJoin='round';
 if(type==='grille'){const hh=16+op*54,ww=w*1.1;c.rotate(sk*.12);c.translate(0,-cv*6);rr(c,-ww/2,-hh/2,ww,hh,Math.min(10,hh/2));c.fill();c.fillStyle=bgC;for(let i=1;i<6;i++)c.fillRect(-ww/2+i*ww/6-2.5,-hh/2+4,5,hh-8)}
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
 const mark=['dots','rings','stripes','whiskers'].includes(type),a=clamp(mark?.55+P.blush*.45+L.blushBase*.2:P.blush+L.blushBase,0,1);if(a<.02)return;
 const {h}=eyeDims(R,NEUTRAL),k=L.cheekScale;c.fillStyle=R.palette.blush;c.strokeStyle=R.palette.blush;c.lineCap='round';
 for(const s of [-1,1]){const x=L.eyeX+s*(L.spacing+(L.mono?70:16)+L.cheekX),y=L.eyeY+h/2+(L.mono?40:26)+L.cheekY;c.globalAlpha=a*.85;c.save();c.translate(x,y);c.scale(k*s,k);
  if(type==='blush'){c.beginPath();c.ellipse(0,0,30,15,0,0,TAU);c.fill()}
  else if(type==='lines'){c.lineWidth=5;for(let i=-1;i<=1;i++){c.beginPath();c.moveTo(i*14-5,8);c.lineTo(i*14+5,-8);c.stroke()}}
  else if(type==='dots'){for(const [dx,dy] of [[-12,-4],[4,-8],[14,4],[-2,8]]){c.beginPath();c.arc(dx,dy,3.5,0,TAU);c.fill()}}
  else if(type==='rings'){c.lineWidth=5;c.beginPath();c.arc(0,0,16,0,TAU);c.stroke()}
  else if(type==='stripes'){for(const dy of [-7,7]){rr(c,-24,dy-4,48,8,4);c.fill()}}
  else if(type==='whiskers'){c.strokeStyle=R.palette.feature;c.lineWidth=4;for(const d of [-1,0,1]){c.beginPath();c.moveTo(4,d*9);c.lineTo(52,d*16-4);c.stroke()}}
  c.restore()}
 c.globalAlpha=1}

function fxAnchor(R){const L=R.layout,{h}=eyeDims(R,NEUTRAL);return [L.eyeX+(L.mono?125:L.spacing+70),L.eyeY-h/2-70]}
function drawFx(c,R,P,t){const fx=P._fx;if(!fx)return;const L=R.layout,col=R.palette.fx,{h}=eyeDims(R,NEUTRAL),[ax,ay]=fxAnchor(R);
 c.fillStyle=col;c.strokeStyle=col;c.lineCap='round';c.textAlign='center';
 if(fx==='sparkle'){[[ax,ay],[2*L.eyeX-ax-6,ay+36],[ax+26,ay+150]].forEach(([x,y],i)=>star(c,x,y,8+7*(.5+.5*Math.sin(t*4+i*2))))}
 else if(fx==='hearts'){for(let i=0;i<3;i++){const p=(t*.5+i/3)%1;c.globalAlpha=1-p;heart(c,ax-14+i*16+Math.sin(p*TAU+i)*10,ay+50-p*90,24)}c.globalAlpha=1}
 else if(fx==='tear'){const p=(t*.7)%1,x=L.eyeX+(L.mono?-40:-L.spacing+16);c.fillStyle='#6cc4ff';c.globalAlpha=1-p*.6;drop(c,x,L.eyeY+h/2+10+p*90,9);c.globalAlpha=1}
 else if(fx==='sweat'){c.fillStyle='#6cc4ff';drop(c,ax+6,ay+40+((t*.4)%1)*22,12)}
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

function drawFace(c,S,R,P,t,o={}){const pal=R.palette,L=R.layout,pt=R.parts;
 c.save();c.setTransform(1,0,0,1,0,0);c.scale(S/480,S/480);
 c.fillStyle=pal.bg;c.fillRect(0,0,480,480);c.translate(240,240);if(o.view){c.scale(o.view.z,o.view.z);c.translate(-o.view.x,-o.view.y)}c.rotate(L.rotation*Math.PI/180);
 if(pt.plate==='round'){c.fillStyle=pal.plate;c.beginPath();c.arc(0,0,226,0,TAU);c.fill()}
 if(o.overlay){c.save();c.strokeStyle='#ff3df2';c.globalAlpha=.5;c.setLineDash([3,6]);c.beginPath();c.moveTo(-240,0);c.lineTo(240,0);c.moveTo(0,-240);c.lineTo(0,240);c.stroke();c.restore()}
 c.save();c.translate(L.faceX+P.headX,L.faceY+P.headY);c.rotate(P.headRot*Math.PI/180);c.scale(L.faceScale,L.faceScale);
 if(pt.plate==='visor'){const hw=L.spacing+125;c.fillStyle=pal.plate;rr(c,L.eyeX-hw,L.eyeY-100,2*hw,200,100);c.fill()}
 const lidC=pt.plate==='none'?pal.bg:pal.plate,mouthBg=pt.plate==='round'?pal.plate:pal.bg;
 drawCheeks(c,R,P);
 for(const s of (L.mono?[0]:[-1,1]))drawEye(c,R,P,s,lidC,t);
 drawMouth(c,R,P,mouthBg,t);drawFx(c,R,P,t);
 if(o.overlay)drawOverlay(c,R,P);
 c.restore();
 if(P._glitch){c.setTransform(1,0,0,1,0,0);c.scale(S/480,S/480);c.fillStyle=pal.eye;for(let i=0;i<5;i++){c.globalAlpha=.18+Math.random()*.2;c.fillRect(0,Math.random()*480,480,3+Math.random()*9)}c.globalAlpha=1}
 c.restore()}

/* ---------- targets, motion, gestures ---------- */
function targetsFor(name,inten,R){const S=ST[name]||ST.neutral,eff=clamp(inten*R.personality.expressiveness,0,1.25),T={...NEUTRAL};
 for(const k in S.t)T[k]=NEUTRAL[k]+(S.t[k]-NEUTRAL[k])*eff;
 T._glyph=S.gl&&inten>=S.gl[1]?S.gl[0]:null;T._fx=S.fx&&inten>=S.fx[1]?S.fx[0]:null;T._eff=eff;return T}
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
 case 'sigh':P.lidTop+=.3*bell;P.headY+=8*bell;P.mouthOpen+=.25*bell;P.browTilt-=6*bell;break;
 case 'glitch':P._glitch=true;P.headX+=(Math.random()-.5)*24*(1-p);break}}

export {base,NEUTRAL,RANGE,ST,ALIAS,GESTURES,EYES,PARTS,PART_NOTE,LAYOUT,PALETTE,PERS,PRESETS,clone,drawFace,targetsFor,applyMotion,applyGesture,eyeDims,TAU,clamp};
