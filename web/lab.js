// The Character Lab. Starts from the page in web/reference, with its vocabulary and characters loaded from the device.
import {loadVocabulary,NEUTRAL,RANGE,ST,ALIAS,GESTURES,EYES,PARTS,PART_NOTE,LAYOUT,PALETTE,PERS,PRESETS,WEATHER,clone,drawFace,drawCaption,targetsFor,applyMotion,weatherMotion,applyGesture,eyeDims,TAU,clamp} from './face.js';

const $=s=>document.querySelector(s),sleep=ms=>new Promise(done=>setTimeout(done,ms));
const dpr=Math.min(2,window.devicePixelRatio||1);

// Calls the device. Throws when it cannot be reached, or with `reply` when it refuses.
async function api(path,body,method=body?'POST':'GET',headers={}){
 const r=await fetch('/api/'+path,{method,signal:AbortSignal.timeout(5000),headers:{...(body&&{'Content-Type':'application/json'}),...headers},body:body&&JSON.stringify(body)});
 const reply=r.status===204?null:await r.json();if(!r.ok)throw Object.assign(new Error(r.status),{reply,status:r.status});return reply}

let catalog,defaultId;
for(;;)try{
 const [c,all,settings]=await Promise.all([api('catalog'),api('characters?full=1'),api('settings')]);
 catalog=c;defaultId=settings.default_character;loadVocabulary(c,Object.fromEntries(all.characters.map(p=>[p.id,p])));break
}catch(e){$('#loading').textContent="Can't reach the device. Trying again…";await sleep(2000)}
$('#loading').remove();$('main').hidden=false;

/* ---------- state ---------- */
let recId=defaultId,rec=clone(PRESETS[recId]);
const ui={state:'neutral',alias:null,intensity:.7,duration:0,then:'neutral',holdUntil:0,talking:false,alive:true,overlay:false,gaze:null,lastGesture:null,tab:'express',caption:''};
let tgt=targetsFor('neutral',.7,rec);const cur={...NEUTRAL};const gest=[];
const alive={nextBlink:2,blinkAt:-1,sacAt:1,sx:0,sy:0,csx:0,csy:0,lookAt:6,lx:0,ly:0,lookUntil:0,talkAt:0,tv:0,ctv:0};

/* ---------- UI build ---------- */
// Names come from anyone on the network.
const esc=s=>s.replace(/[&<>"']/g,c=>`&#${c.charCodeAt()};`);
const opt=(v,l)=>`<option value="${v}">${l}</option>`;
const groups=[...new Set(Object.values(ST).map(s=>s.g))];
const stateOpts=groups.map(g=>`<optgroup label="${g}">${Object.keys(ST).filter(k=>ST[k].g===g).map(k=>opt(k,k)).join('')}</optgroup>`).join('');
$('#state').innerHTML=stateOpts;$('#then').innerHTML=stateOpts;
$('#aliases').innerHTML=Object.keys(ALIAS).sort().map(a=>`<option value="${a}">`).join('');
$('#gestures').innerHTML=Object.keys(GESTURES).map(g=>`<button data-g="${g}">${g.replace('_',' ')}</button>`).join('');
$('#parts').innerHTML=Object.keys(PARTS).map(p=>`<label>${p}<select data-part="${p}">${PARTS[p].map(v=>opt(v,v)).join('')}</select></label>`).join('');
$('#layout').innerHTML=LAYOUT.map(([title,part,items])=>`<div class="sub" data-sub="${part}"><h4>${title}</h4><div class="two">${items.map(([k,a,b,st,l])=>`<label>${l} <input type="range" data-lay="${k}" min="${a}" max="${b}" step="${st}"></label>`).join('')}${part==='eye'?`<label>Count<select data-lay="mono">${opt('false','Two eyes')}${opt('true','One (cyclops)')}</select></label>`:''}</div>${part==='face'?`<div class="row" style="margin-top:6px">${[0,90,180,-90].map(r=>`<button data-rot="${r}">${r}°</button>`).join('')}</div>`:''}</div>`).join('');
$('#palette').innerHTML=Object.entries(PALETTE).map(([k,l])=>`<label>${l}<input type="color" data-pal="${k}"></label>`).join('');
// Game day lends a followed team's colors; a character can keep its own (firmware with team_colors).
$('#palette').insertAdjacentHTML('afterend','<label class="check" id="teamrow"><input type="checkbox" id="teamcolors"> Wears a followed team\'s colors on game day</label>');
$('#teamcolors').onchange=e=>{rec.team_colors=e.target.checked;changed()};
// One row for each weather condition. A reaction is replaced whole, so the device never mixes old and new fields.
const MOTIONS=['bob','bounce','sway','scan','tremble','spin','glitch'],FXS=['sparkle','hearts','dots','exclaim','question','sweat','tear','anger','zzz','feathers','steam','fireworks'];
const LOOKS={up:{x:0,y:-.8},down:{x:0,y:.8},left:{x:-.8,y:0},right:{x:.8,y:0}};
const lookName=g=>!g?'':Object.keys(LOOKS).find(k=>LOOKS[k].x===g.x&&LOOKS[k].y===g.y)??'custom';
$('#reactions').innerHTML=`<div class="rx head"><span></span><span>Rests on</span><span>Intensity</span><span>Effect</span><span>Adds motion</span><span>When it starts</span><span>Looks</span></div>`+
 Object.entries(WEATHER).map(([k,l])=>`<div class="rx" data-wx="${k}"><b>${l}</b>`+
  `<select data-wf="state" aria-label="${l}: rests on">${opt('','—')}${stateOpts}</select>`+
  `<input type="range" data-wf="intensity" min="0" max="1" step="0.05" aria-label="${l}: intensity">`+
  `<select data-wf="fx" aria-label="${l}: effect">${opt('','—')}${FXS.map(v=>opt(v,v)).join('')}</select>`+
  `<select data-wf="motion" aria-label="${l}: motion">${opt('','—')}${MOTIONS.map(v=>opt(v,v)).join('')}</select>`+
  `<select data-wf="gesture" aria-label="${l}: gesture">${opt('','—')}${Object.keys(GESTURES).map(v=>opt(v,v.replace('_',' '))).join('')}</select>`+
  `<select data-wf="gaze" aria-label="${l}: looks">${opt('','—')}${Object.keys(LOOKS).map(v=>opt(v,v)).join('')}<option value="custom" hidden>custom</option></select></div>`).join('');
function setReaction(k,field,value){const r={...rec.weather[k]};
 if(field==='intensity')r.intensity=+value;
 else if(field==='gaze'){if(value==='custom')return;if(value)r.gaze=LOOKS[value];else delete r.gaze}
 else if(value){r[field]=value;if(field==='state'&&r.intensity==null)r.intensity=.5}
 else{delete r[field];if(field==='state')delete r.intensity}
 rec.weather[k]=r}
const weatherParts=['sun','moon','cloud','fog','wind','rain','snow','lightning','readout'];
const hasWeather=R=>weatherParts.some(p=>R.parts[p]!=='none');
/* ---------- sky preview ---------- */
// Skies to try a character under. Live asks the device for the weather it has.
const SKIES={sunny:{},cloudy:{clouds:.6},overcast:{clouds:.95},windy:{clouds:.4,wind:.8},rain:{clouds:.9,rain:.7,wind:.2},storm:{clouds:1,rain:1,wind:.7,storm:true},
 snow:{clouds:.8,snow:.8},fog:{fog:.8,clouds:.2},none:null,live:null};
const SKY_LABEL={sunny:'Sunny',cloudy:'Partly cloudy',overcast:'Overcast',windy:'Windy',rain:'Rain',storm:'Thunderstorm',snow:'Snow',fog:'Fog',none:'No sky',live:'Live from the device'};
const skyUi={cond:'sunny',time:11,temp:72,clouds:0,wind:0,live:null};
// Sunrise at 6:30 and sunset at 19:30 for the preview.
// Today's moon at the slider's hour: its phase from the date, and up for twelve hours around the time it is highest,
// which comes about 50 minutes later each day, at noon when new and at midnight when full.
function previewMoon(h){const phase=((Date.now()/1000-947182440)/86400/29.530588853%1+1)%1,rise=(h-(12+phase*24-6)+48)%24/12;return {phase,moon:rise<=1?rise:-1,south:false}}
function previewSky(){if(skyUi.cond==='none')return null;if(skyUi.cond==='live')return skyUi.live;
 const h=skyUi.time,day=h>=6.5&&h<19.5,sun=day?(h-6.5)/13:((h-19.5+24)%24)/11;
 return {day,sun,...previewMoon(h),fog:0,rain:0,snow:0,storm:false,temperature:skyUi.temp,unit:'F',...SKIES[skyUi.cond],clouds:skyUi.clouds,wind:skyUi.wind}}
// The sky a weather part's tile shows itself under.
function tileSky(p){const base={day:true,sun:.3,clouds:0,wind:0,fog:0,rain:0,snow:0,storm:false,temperature:72,unit:'F'};
 return {...base,...{moon:{day:false,sun:.35},cloud:{clouds:.5},fog:{fog:.8},wind:{wind:.8,clouds:.2},rain:{clouds:.6,rain:.7},snow:{clouds:.6,snow:.8},lightning:{clouds:.9,rain:.5,storm:true},readout:{sun:.5,clouds:.2}}[p]}}
async function liveSky(){try{const r=await fetch('/api/weather');if(!r.ok)throw new Error(r.status);const w=await r.json();
  skyUi.live=w.sky??null;$('#skylive').textContent=w.sky?`${w.place||'Live'}: ${w.summary||''}`:'The device has no weather yet. Set a place in Settings.'}
 catch{skyUi.live=null;$('#skylive').textContent='Could not reach the device for its weather.'}
 $('#skylive').hidden=false}
$('#skycond').innerHTML=Object.keys(SKIES).map(k=>`<option value="${k}">${SKY_LABEL[k]}</option>`).join('');
function syncSky(){const h=Math.floor(skyUi.time),m=Math.round((skyUi.time-h)*60);$('#skytimev').textContent=`${h}:${String(m).padStart(2,'0')}`;$('#skytempv').textContent=`${skyUi.temp}°F`;
 $('#skycloudsv').textContent=Math.round(skyUi.clouds*100)+'%';$('#skywindv').textContent=Math.round(skyUi.wind*100)+'%';$('#skyclouds').value=skyUi.clouds;$('#skywind').value=skyUi.wind;
 for(const k of ['skytime','skytemp','skyclouds','skywind'])$('#'+k).disabled=skyUi.cond==='live'||skyUi.cond==='none';
 $('#skycond').value=skyUi.cond;$('#skytime').value=skyUi.time;$('#skytemp').value=skyUi.temp;$('#skylive').hidden=skyUi.cond!=='live'}
$('#skycond').addEventListener('change',e=>{skyUi.cond=e.target.value;const p=SKIES[skyUi.cond];if(p){skyUi.clouds=p.clouds??0;skyUi.wind=p.wind??0}syncSky();if(skyUi.cond==='live')liveSky()});
$('#skyclouds').addEventListener('input',e=>{skyUi.clouds=+e.target.value;syncSky()});
$('#skywind').addEventListener('input',e=>{skyUi.wind=+e.target.value;syncSky()});
$('#skytime').addEventListener('input',e=>{skyUi.time=+e.target.value;syncSky()});
$('#skytemp').addEventListener('input',e=>{skyUi.temp=+e.target.value;syncSky()});
syncSky();
// The same rules as the device (lib/weather and the director): which conditions the preview sky has, and what the character does about them.
const WINDY_LEVEL=1/3,HOT=85,COLD=40;
function conditions(sky){const c=sky.storm?'storm':sky.snow>0?'snow':sky.rain>0?'rain':sky.fog>0&&sky.wind<WINDY_LEVEL?'fog':sky.wind>=WINDY_LEVEL?'wind':sky.clouds>=.4?'cloudy':sky.day?'sunny':'night';
 const f=sky.unit==='C'?sky.temperature*9/5+32:sky.temperature;return {sky:c,temperature:f>=HOT?'hot':f<=COLD?'cold':null}}
let lastConditions=null;
function weatherMood(){const sky=hasWeather(rec)?previewSky():null;
 if(!sky){lastConditions=null;return null}
 const c=conditions(sky),was=lastConditions;lastConditions=c;
 if(was)for(const k of ['sky','temperature']){const g=c[k]&&c[k]!==was[k]&&rec.weather[c[k]]?.gesture;if(g)gest.push({g,start:performance.now()/1000,dur:GESTURES[g]/1000})}
 if(ui.state!=='neutral'||ui.caption)return null;
 const s=rec.weather[c.sky]||{},h=c.temperature?rec.weather[c.temperature]||{}:{};
 const rest=s.state?s:h.state?h:null;
 return {state:rest?.state??'neutral',intensity:rest?rest.intensity??.7:ui.intensity,fx:h.fx||s.fx||null,motions:[s.motion,h.motion].filter(Boolean),gaze:s.gaze||h.gaze||null}}
$('#personality').innerHTML=Object.entries(PERS).map(([k,[a,b,l]])=>`<label title="${l}">${k} <input type="range" data-per="${k}" min="${a}" max="${b}" step="0.01"></label>`).join('');
$('#tabs').innerHTML=[['express','Express message'],['recipe','Character recipe'],['catalog','Discovery catalog']].map(([k,l])=>`<button data-tab="${k}">${l}</button>`).join('');
$('#bus').innerHTML=Object.keys(NEUTRAL).map(k=>`<div><span>${k}<br><em>${RANGE[k][2]}</em></span><span class="bar"><u></u><i></i></span><code></code></div>`).join('');
const busRows=[...document.querySelectorAll('#bus>div')];
busRows.forEach((r,i)=>{const k=Object.keys(NEUTRAL)[i],[a,b]=RANGE[k];r.querySelector('u').style.left=((NEUTRAL[k]-a)/(b-a)*100)+'%'});

function syncControls(){
 document.querySelectorAll('[data-part]').forEach(s=>s.value=rec.parts[s.dataset.part]);
 document.querySelectorAll('[data-lay]').forEach(s=>s.value=String(rec.layout[s.dataset.lay]));
 document.querySelectorAll('[data-pal]').forEach(s=>s.value=rec.palette[s.dataset.pal]);
 document.querySelectorAll('[data-per]').forEach(s=>s.value=rec.personality[s.dataset.per]);
 document.querySelectorAll('[data-wx]').forEach(row=>{const r=rec.weather[row.dataset.wx]??{};
  row.querySelectorAll('[data-wf]').forEach(s=>{const f=s.dataset.wf;s.value=f==='gaze'?lookName(r.gaze):f==='intensity'?(r.intensity??.5):(r[f]??'');if(f==='intensity')s.disabled=!r.state})});
 $('#weathernote').hidden=hasWeather(rec);
 $('#teamrow').hidden=!('team_colors' in rec);$('#teamcolors').checked=rec.team_colors!==false;
 $('#preset').value=recId;
 document.querySelectorAll('[data-sub]').forEach(d=>{const p=d.dataset.sub;d.classList.toggle('off',(p==='brow'||p==='mouth'||p==='cheeks')&&rec.parts[p]==='none'||p==='sky'&&!hasWeather(rec))})}

/* ---------- messages ---------- */
function diff(a,b){const o={};for(const k in a){if(typeof a[k]==='object'){const d=diff(a[k],b[k]);if(Object.keys(d).length)o[k]=d}else if(a[k]!==b[k])o[k]=a[k]}return o}
// Weather reactions differ whole, because the device replaces a condition's reaction whole.
const wdiff=(a,b)=>Object.fromEntries(Object.keys(a).filter(k=>JSON.stringify(a[k])!==JSON.stringify(b?.[k])).map(k=>[k,a[k]]));
function changes(){const {parts,layout,palette,personality,sound,weather}=rec,o=diff({parts,layout,palette,personality,...(sound&&{sound})},PRESETS[recId]),w=wdiff(weather,PRESETS[recId].weather);if(Object.keys(w).length)o.weather=w;if('team_colors' in rec&&rec.team_colors!==PRESETS[recId].team_colors)o.team_colors=rec.team_colors;return o}
const modified=()=>Object.keys(changes()).length>0;
function recipe(){const p=PRESETS[recId];return {id:recId,name:p.name,parts:rec.parts,layout:rec.layout,palette:rec.palette,personality:rec.personality,...(rec.sound&&{sound:rec.sound}),weather:rec.weather}}
function expressMsg(){const m={character:recId,state:ui.alias||ui.state,intensity:+ui.intensity.toFixed(2)};
 if(ui.caption)m.caption=ui.caption;
 if(ui.duration){m.duration_ms=ui.duration;m.then=ui.then}
 if(ui.gaze)m.gaze={x:+ui.gaze.x.toFixed(2),y:+ui.gaze.y.toFixed(2)};
 if(ui.lastGesture)m.gesture=ui.lastGesture;
 if(ui.talking)m.speak={mode:'babble'};
 if(modified()){const {team_colors,...look}=changes();if(Object.keys(look).length)m.overrides=look}return m}
const NOTES={express:'POST /api/express',recipe:'The whole character, with your changes',catalog:'GET /api/catalog: what a caller can ask for'};
function renderJson(){const data=ui.tab==='express'?expressMsg():ui.tab==='recipe'?recipe():catalog;
 $('#json').textContent=JSON.stringify(data,null,2);$('#tabnote').textContent=NOTES[ui.tab];
 document.querySelectorAll('[data-tab]').forEach(b=>b.classList.toggle('on',b.dataset.tab===ui.tab));
 $('#copycurl').hidden=ui.tab!=='express';$('#modified').textContent=modified()?'modified':'';keep();status();follow()}

/* ---------- thumbnails ---------- */
function viewFor(R,part){const L=R.layout,{h}=eyeDims(R,NEUTRAL),f=L.faceScale,X=v=>L.faceX+v*f,Y=v=>L.faceY+v*f;
 if(!part){const lo=L.eyeY-h/2-L.browGap,hi=R.parts.mouth!=='none'?L.mouthY+30:L.eyeY+h/2+(R.parts.cheeks!=='none'?50:10);return {z:clamp(380/((hi-lo+120)*f),1,1.6),x:X(L.eyeX),y:Y((lo+hi)/2)}}
 if(part==='mouth')return {z:2.1,x:X(L.mouthX),y:Y(L.mouthY+8)};
 if(part==='cheeks')return {z:1.5,x:X(L.eyeX),y:Y(L.eyeY+h/2+10)};
 if(part==='plate'||part==='flair')return null;
 if(part==='beard')return {z:1.3,x:X(L.mouthX),y:Y(L.mouthY+40)};
 if(part==='nose')return {z:1.6,x:X(L.mouthX),y:Y((L.eyeY+L.mouthY)/2)};
 const span=(L.mono?1:2*L.spacing)+EYES[R.parts.eye].w*L.eyeScale*(L.mono?1.35:1)+60;return {z:clamp(440/(span*f),1,1.6),x:X(L.eyeX),y:Y(L.eyeY-(part==='brow'?28:12))}}
function thumb(cv,R,state,inten,view,sky){const S=Math.round(cv.clientWidth*dpr)||200;if(cv.width!==S){cv.width=S;cv.height=S}
 const P=targetsFor(state,inten,R);drawFace(cv.getContext('2d'),S,R,P,1.3,{view:view===undefined?viewFor(R):view,sky})}
function buildGallery(){$('#gallery').innerHTML=Object.entries(ST).map(([k,s])=>`<button class="tile" data-st="${k}"><canvas></canvas><b>${k}</b><span>${s.a.slice(0,4).map(a=>a.replace('@',' @')).join(', ')}</span></button>`).join('')}
function buildMatrix(){$('#matrix').innerHTML=Object.keys(PARTS).map(p=>`<div class="mrow"><div><h3>${p}</h3><p>${PART_NOTE[p]}</p></div><div class="mtiles">${PARTS[p].map(v=>`<button class="tile" data-mp="${p}" data-mv="${v}"><canvas></canvas><b>${v}</b></button>`).join('')}</div></div>`).join('')}
function buildPresets(){const all=Object.values(PRESETS),mine=all.filter(p=>!p.built_in).sort((a,b)=>a.name.localeCompare(b.name)),rest=all.filter(p=>p.built_in);
 const group=(label,list)=>list.length?`<optgroup label="${label}">${list.map(p=>opt(p.id,esc(p.name)+(p.id===defaultId?' (default)':''))).join('')}</optgroup>`:'';
 $('#preset').innerHTML=group('Saved',mine)+group('Built-in',rest);$('#preset').value=recId;
 $('#presets').innerHTML=[...mine,...rest].map(p=>`<button class="tile" data-pr="${p.id}"><canvas></canvas><b>${esc(p.name)}</b><span>${esc(p.blurb)}</span></button>`).join('')}
$('#ramp').innerHTML=[0,.25,.5,.75,1].map(v=>`<div><canvas data-ri="${v}"></canvas>${v.toFixed(2)}</div>`).join('');
buildGallery();buildMatrix();buildPresets();
let thumbTimer=0;
function redrawThumbs(){clearTimeout(thumbTimer);thumbTimer=setTimeout(()=>{
 document.querySelectorAll('#gallery .tile').forEach(b=>{thumb(b.querySelector('canvas'),rec,b.dataset.st,ui.intensity);b.classList.toggle('on',b.dataset.st===ui.state)});
 document.querySelectorAll('#matrix .tile').forEach(b=>{const p=b.dataset.mp,v=b.dataset.mv,R=clone(rec);R.parts[p]=v;const wx=weatherParts.includes(p);thumb(b.querySelector('canvas'),R,p==='flair'?'excited':p==='mouth'||p==='cheeks'?'happy':'neutral',p==='cheeks'||p==='flair'?.9:.6,wx?null:viewFor(R,p),wx?tileSky(p):undefined);b.classList.toggle('on',rec.parts[p]===v)});
 document.querySelectorAll('#presets .tile').forEach(b=>{thumb(b.querySelector('canvas'),PRESETS[b.dataset.pr],'happy',.6);b.classList.toggle('on',b.dataset.pr===recId)});
 redrawRamp()},90)}
function redrawRamp(){$('#rampname').textContent=ui.state;document.querySelectorAll('#ramp canvas').forEach(c=>thumb(c,rec,ui.state,+c.dataset.ri))}

/* ---------- actions ---------- */
function setState(name,inten,alias){ui.state=name;ui.alias=alias||null;ui.lastGesture=null;if(inten!=null)ui.intensity=inten;
 $('#state').value=name;$('#intensity').value=ui.intensity;$('#intout').textContent=ui.intensity.toFixed(2);
 syncChips&&syncChips();tgt=targetsFor(name,ui.intensity,rec);ui.holdUntil=ui.duration?performance.now()/1000+ui.duration/1000:0;
 renderJson();redrawThumbs()}
function changed(){tgt=targetsFor(ui.state,ui.intensity,rec);renderJson();redrawThumbs()}
async function loadPreset(id){
 if(modified()&&await ask(`Discard your changes to ${PRESETS[recId].name}?`,{'':'Keep editing',yes:'Discard changes'})!=='yes'){syncControls();return}
 load(id)}
function load(id){recId=id;rec=clone(PRESETS[id]);syncControls();changed()}
function resolveAlias(v){v=v.trim().toLowerCase().replace(/\s+/g,'_');const r=ALIAS[v];
 if(!r){$('#resolve').textContent=v?`"${v}" is not a known state or alias`:'';return}
 $('#resolve').textContent=`${v} → ${r.state}${r.intensity!=null?' @ '+r.intensity:''}`;setState(r.state,r.intensity,v)}

$('#state').onchange=e=>setState(e.target.value);
$('#alias').onchange=e=>resolveAlias(e.target.value);
$('#alias').onkeydown=e=>{if(e.key==='Enter')resolveAlias(e.target.value)};
$('#intensity').oninput=e=>{ui.intensity=+e.target.value;$('#intout').textContent=ui.intensity.toFixed(2);changed()};
$('#duration').onchange=e=>{ui.duration=+e.target.value;setState(ui.state,null,ui.alias)};
$('#then').onchange=e=>{ui.then=e.target.value;renderJson()};
$('#preset').onchange=e=>loadPreset(e.target.value);
$('#layout').addEventListener('click',e=>{const r=e.target.dataset.rot;if(r!=null){rec.layout.rotation=+r;syncControls();changed()}});
$('#gestures').onclick=e=>{const g=e.target.dataset.g;if(!g)return;gest.push({g,start:performance.now()/1000,dur:GESTURES[g]/1000});ui.lastGesture=g;renderJson();if(live)send({gesture:g}).catch(()=>{})};
$('#talk').onclick=e=>{ui.talking=!ui.talking;e.target.classList.toggle('on',ui.talking);renderJson()};
$('#alive').onclick=e=>{ui.alive=!ui.alive;e.target.classList.toggle('on',ui.alive)};
$('#overlay').onclick=e=>{ui.overlay=!ui.overlay;e.target.classList.toggle('on',ui.overlay)};
$('#tabs').onclick=e=>{if(e.target.dataset.tab){ui.tab=e.target.dataset.tab;renderJson()}};
// The device has no HTTPS, so browsers do not offer navigator.clipboard here.
function copy(button,text){const area=document.createElement('textarea'),label=button.dataset.label??=button.textContent;area.value=text;area.style='position:fixed;opacity:0';
 document.body.append(area);area.select();const ok=document.execCommand('copy');area.remove();button.focus();
 button.textContent=ok?'Copied':'Select and copy';setTimeout(()=>button.textContent=label,1500)}
$('#copy').onclick=e=>copy(e.target,$('#json').textContent);
$('#copycurl').onclick=e=>copy(e.target,`curl --json '${JSON.stringify(expressMsg()).replaceAll("'","'\\''")}' ${location.origin}/api/express`);
$('#caption').oninput=e=>{ui.caption=e.target.value;renderJson()};
document.addEventListener('input',e=>{const d=e.target.dataset;if(!d)return;
 if(d.part){rec.parts[d.part]=e.target.value;syncControls();changed()}
 else if(d.lay){rec.layout[d.lay]=d.lay==='mono'?e.target.value==='true':+e.target.value;changed()}
 else if(d.pal){rec.palette[d.pal]=e.target.value;changed()}
 else if(d.per){rec.personality[d.per]=+e.target.value;changed()}
 else if(d.wf){setReaction(e.target.closest('[data-wx]').dataset.wx,d.wf,e.target.value);syncControls();changed()}});
document.addEventListener('change',e=>{if(e.target.dataset&&e.target.dataset.part)changed()});
$('#gallery').onclick=e=>{const b=e.target.closest('[data-st]');if(b)setState(b.dataset.st)};
$('#matrix').onclick=e=>{const b=e.target.closest('[data-mp]');if(b){rec.parts[b.dataset.mp]=b.dataset.mv;syncControls();changed()}};
$('#presets').onclick=e=>{const b=e.target.closest('[data-pr]');if(b){loadPreset(b.dataset.pr);window.scrollTo({top:0,behavior:'smooth'})}};
const pad=$('#pad'),dot=$('#dot');
function setGaze(e){const r=pad.getBoundingClientRect();ui.gaze={x:clamp((e.clientX-r.left)/r.width*2-1,-1,1),y:clamp((e.clientY-r.top)/r.height*2-1,-1,1)};
 dot.style.left=((ui.gaze.x+1)*50)+'%';dot.style.top=((ui.gaze.y+1)*50)+'%';$('#gazeinfo').textContent=`x ${ui.gaze.x.toFixed(2)} · y ${ui.gaze.y.toFixed(2)}`;renderJson()}
pad.onpointerdown=e=>{pad.setPointerCapture(e.pointerId);setGaze(e)};
pad.onpointermove=e=>{if(pad.hasPointerCapture(e.pointerId))setGaze(e)};
$('#gazeauto').onclick=()=>{ui.gaze=null;dot.style.left='50%';dot.style.top='50%';$('#gazeinfo').textContent='auto';renderJson()};
window.addEventListener('resize',redrawThumbs);
const PANELS=[['mood','Mood'],['gaze','Gaze'],['parts','Parts'],['place','Place'],['color','Color'],['feel','Feel'],['weather','Weather']];
$('#ptabs').innerHTML=PANELS.map(([k,l])=>`<button data-pt="${k}">${l}</button>`).join('');
function showPanel(k){document.querySelectorAll('[data-panel]').forEach(g=>g.classList.toggle('show',g.dataset.panel===k));document.querySelectorAll('[data-pt]').forEach(b=>b.classList.toggle('on',b.dataset.pt===k))}
$('#ptabs').onclick=e=>{const k=e.target.dataset.pt;if(!k)return;showPanel(k);const pn=document.querySelector('[data-panel].show'),want=$('#ptabs').getBoundingClientRect().bottom+8,top=pn.getBoundingClientRect().top;if(top<want)window.scrollBy({top:top-want,behavior:'smooth'})};showPanel('mood');
$('#schips').innerHTML=Object.keys(ST).map(k=>`<button data-sc="${k}">${k}</button>`).join('');
$('#schips').onclick=e=>{const k=e.target.dataset.sc;if(k){$('#alias').value='';$('#resolve').textContent='';setState(k)}};
function syncChips(){document.querySelectorAll('[data-sc]').forEach(b=>{const on=b.dataset.sc===ui.state;b.classList.toggle('on',on);
 if(on){const p=b.parentElement;if(p.scrollWidth>p.clientWidth+4)p.scrollTo({left:b.offsetLeft-p.offsetLeft-p.clientWidth/2+b.offsetWidth/2,behavior:'smooth'})}})}
const mcv=$('#main');
function faceGaze(e){const r=mcv.getBoundingClientRect(),L=rec.layout,x=(e.clientX-r.left)/r.width*480-240-L.faceX-L.eyeX,y=(e.clientY-r.top)/r.height*480-240-L.faceY-L.eyeY;
 ui.gaze={x:clamp(x/170,-1,1),y:clamp(y/170,-1,1)};dot.style.left=((ui.gaze.x+1)*50)+'%';dot.style.top=((ui.gaze.y+1)*50)+'%';$('#gazeinfo').textContent='following finger';follow()}
mcv.onpointerdown=e=>{mcv.setPointerCapture(e.pointerId);faceGaze(e)};
mcv.onpointermove=e=>{if(mcv.hasPointerCapture(e.pointerId))faceGaze(e)};
mcv.onpointerup=mcv.onpointercancel=()=>{ui.gaze=null;dot.style.left='50%';dot.style.top='50%';$('#gazeinfo').textContent='auto';renderJson()};


/* ---------- the device ---------- */
const me='Character Lab '+Math.random().toString(36).slice(2,6);  // tells two open pages apart
// Live follow is one setting with the app's "Follow on the display", kept in the browser. While it is on, the page holds
// the display (hold_ms, renewed every few seconds): other programs' messages wait, and the newest shows when it lets go.
const FOLLOW='espbuddy-follow',HOLD=15000,keepFollow=on=>{try{localStorage[FOLLOW]=on?'1':'0'}catch(_){}};
let heldAt=0;
let online=true,live=(()=>{try{return localStorage[FOLLOW]==='1'}catch(_){return false}})(),busy=false,sent='',note={text:''},noteTimer,showing='';

function status(){
 const n=online?note:{text:"Can't reach the device. Your edits are kept in this browser.",warn:true};
 $('#status').textContent=n.text||showing;$('#status').classList.toggle('warn',!!n.warn);
 for(const id of ['show','live','saveas','rename','default','delete','import','undo'])$('#'+id).disabled=!online;
 $('#save').disabled=!online||!modified();
 for(const id of ['save','rename','delete'])$('#'+id).hidden=PRESETS[recId].built_in;
 $('#default').hidden=recId===defaultId;$('#exportall').disabled=Object.values(PRESETS).every(p=>p.built_in);
 $('#live').classList.toggle('on',live);$('#live').setAttribute('aria-pressed',live)}

function say(text,warn=false,lasts=8000){note={text,warn};clearTimeout(noteTimer);if(lasts)noteTimer=setTimeout(say,lasts,'',false,0);status()}

async function send(message){
 try{const reply=await api('express',{...message,caller:me,...(live?{hold_ms:HOLD}:{})});online=true;if(live)heldAt=Date.now();
  if(reply.warnings.length)say(reply.warnings.map(w=>`${w.field} ${w.message}`).join('. '),true);seen(reply);return reply}
 catch(e){if(e.reply)say(problem(e),true);else online=false;throw e}
 finally{status()}}

const problem=e=>e.status===412?'This character was changed somewhere else. Reload the page to see it.':e.reply?`${e.reply.error.field??''} ${e.reply.error.message}`.trim():"Can't reach the device";
function seen(s){showing=`On the display: ${PRESETS[s.character]?.name??s.character}, ${s.requested_state}${s.waiting!=null?`. ${s.waiting||'A program'} is waiting until live follow is off`:''}`}

// What live follow sends. The page plays gestures and timed faces itself, so they must not start again at every edit.
function liveMessage(){const {gesture,duration_ms,then,...m}=expressMsg();return m}

// Sends the newest edit, at most 10 times a second.
async function follow(){
 if(!live||busy||!online)return;
 const m=liveMessage(),text=JSON.stringify(m);if(text===sent)return;
 busy=true;const pause=sleep(100);
 try{await send(m);sent=text}catch(e){if(e.reply)sent=text}
 await pause;busy=false;follow()}

async function poll(){
 if(!document.hidden){
  try{const s=await api('state');online=true;seen(s);
   // Keep the hold. If it lapsed, while the page was hidden, show the face again.
   if(live&&!busy){if(s.held_by==null)sent='';else if(Date.now()-heldAt>5000)send({}).catch(()=>{})}}
  catch(e){online=false}
  status();follow()}
 setTimeout(poll,2000)}

$('#live').onclick=()=>{live=!live;keepFollow(live);sent='';say(live?'Other programs wait while live follow is on.':'');
 if(live)follow();else api('express',{caller:me,hold_ms:0}).catch(()=>{})};
$('#show').onclick=async e=>{const b=e.target;say('');try{await send(expressMsg());sent=JSON.stringify(liveMessage());b.textContent='Shown'}catch(_){b.textContent='Not shown'}
 setTimeout(()=>b.textContent='Show on device',1500)};

/* ---------- unsaved work ---------- */
const KEEP='espbuddy-lab';
function keep(){try{localStorage[KEEP]=JSON.stringify({id:recId,changes:changes(),state:ui.state,alias:ui.alias,intensity:ui.intensity,caption:ui.caption})}catch(_){}}
function restore(){ui.state='happy';
 try{const k=JSON.parse(localStorage[KEEP]);if(!PRESETS[k.id]||!ST[k.state])return;
  recId=k.id;rec=clone(PRESETS[recId]);for(const s in k.changes)if(typeof k.changes[s]==='object')Object.assign(rec[s],k.changes[s]);else rec[s]=k.changes[s];
  Object.assign(ui,{state:k.state,alias:k.alias,intensity:k.intensity,caption:k.caption});$('#caption').value=ui.caption}catch(_){}}

/* ---------- saved characters ---------- */
// Asks with the given buttons, by value, and resolves to the one pressed, or '' on Escape. With `name`, also asks for a name.
function ask(text,buttons,name){const d=$('#ask'),input=d.querySelector('input');
 d.querySelector('p').textContent=text;input.hidden=input.disabled=name==null;input.value=name??'';
 d.querySelector('.row').innerHTML=Object.entries(buttons).map(([v,l])=>`<button value="${v}"${v?'':' formnovalidate'}>${l}</button>`).join('');
 d.returnValue='';d.showModal();if(name!=null)input.select();
 return new Promise(done=>d.onclose=()=>done(d.returnValue))}
async function askName(text,name){return await ask(text,{save:'Save','':'Cancel'},name)?$('#ask input').value.trim():''}

const content=({name,blurb,team_colors,parts,layout,palette,personality,weather})=>({name,blurb,...(team_colors!=null&&{team_colors}),parts,layout,palette,personality,weather});
const edited=()=>content({...PRESETS[recId],...rec,name:PRESETS[recId].name});

// Saves unless the character has changed since this page last saw it, which throws with status 412.
async function store(id,character,anyway=false){
 const condition=anyway?{}:PRESETS[id]?{'If-Match':`"${PRESETS[id].etag}"`}:{'If-None-Match':'*'};
 const {warnings,...saved}=await api('characters/'+id,character,'PUT',condition);PRESETS[id]=saved;listed()}
function listed(){buildPresets();changed()}

// Saves under a new id made from the name, and returns the id.
async function create(character){
 const plain=character.name.normalize('NFD').replace(/[\u0300-\u036f]/g,'').toLowerCase().replace(/[^a-z0-9]+/g,'_').replace(/^_/,'').slice(0,28).replace(/_$/,'')||'character';
 for(let n=1;;n++){const id=n>1?`${plain}_${n}`:plain;if(PRESETS[id])continue;
  try{await store(id,character);return id}catch(e){if(e.status!==412)throw e}}}  // taken since this page loaded

const action=(id,run)=>$('#'+id).onclick=async()=>{try{await run()}catch(e){say(problem(e),true)}};
action('save',async()=>{const id=recId,name=PRESETS[id].name;
 try{await store(id,edited())}catch(e){if(e.status!==412)throw e;
  if(await ask(`${name} was changed or deleted somewhere else. Replace it with this version?`,{'':'Keep editing',yes:'Replace'})!=='yes')return;
  await store(id,edited(),true)}
 say(`Saved ${name}.`)});
action('saveas',async()=>{const name=await askName('Name for the new character',PRESETS[recId].name+' 2');if(!name)return;
 const id=await create({...edited(),name});load(id);say(`Saved ${name}. Its id is ${id}.`)});
action('rename',async()=>{const id=recId,name=await askName('New name',PRESETS[id].name);if(name)await store(id,{...content(PRESETS[id]),name})});
action('default',async()=>{defaultId=(await api('settings',{default_character:recId},'PATCH')).default_character;listed();say(`${PRESETS[recId].name} now appears when the device starts.`)});

let undoTimer;
action('delete',async()=>{const id=recId,old=PRESETS[id],edits=rec,wasDefault=id===defaultId;
 await api('characters/'+id,null,'DELETE',{'If-Match':`"${old.etag}"`});
 if(wasDefault)defaultId=(await api('settings')).default_character;
 delete PRESETS[id];load(defaultId);listed();say(`Deleted ${old.name}.`,false,10000);
 $('#undo').hidden=false;clearTimeout(undoTimer);undoTimer=setTimeout(()=>$('#undo').hidden=true,10000);
 action('undo',async()=>{$('#undo').hidden=true;await store(id,content(old));
  if(wasDefault)defaultId=(await api('settings',{default_character:id},'PATCH')).default_character;
  if(!modified()){recId=id;rec=edits;syncControls()}
  listed();say(`${old.name} is back.`)})});

function download(name,characters){const a=document.createElement('a');a.download=name+'.json';
 a.href=URL.createObjectURL(new Blob([JSON.stringify({schema:1,characters},null,1)],{type:'application/json'}));a.click();setTimeout(()=>URL.revokeObjectURL(a.href),60000)}
$('#exportone').onclick=()=>download(recId,[{id:recId,...edited()}]);
$('#exportall').onclick=()=>download('espbuddy-characters',Object.values(PRESETS).filter(p=>!p.built_in).map(p=>({id:p.id,...content(p)})));

$('#import').onclick=()=>$('#file').click();
$('#file').onchange=async e=>{const file=e.target.files[0];let list;
 try{const data=JSON.parse(await file.text());list=data.characters??[data];if(!list.every(c=>typeof c.name==='string'))throw 0}
 catch(_){say(`${file.name} does not hold characters.`,true);return}
 finally{e.target.value=''}
 const untouched=!modified(),failed=[];let added=0;
 for(const c of list)try{
  const old=PRESETS[c.id];
  if(!c.id)await create(content(c));
  else if(!old)await store(c.id,content(c));
  else if(!Object.keys(diff(content(c),content(old))).length)continue;  // already here
  else{const choice=await ask(`This device already has ${old.name} (${c.id}). What about the one in the file?`,{...(!old.built_in&&{replace:'Replace'}),both:'Keep both',skip:'Skip'});
   if(!choice)break;
   if(choice==='skip')continue;
   if(choice==='both')await create(content(c));else await store(c.id,content(c),true)}
  added++}catch(x){failed.push(`${c.name}: ${problem(x)}`)}
 if(untouched){rec=clone(PRESETS[recId]);syncControls();changed()}
 say([`Imported ${added} of ${list.length} characters.`,...failed].join(' '),failed.length>0)};

/* ---------- loop ---------- */
const mc=$('#main'),mctx=mc.getContext('2d');let last=performance.now()/1000,frames=0,fpsT=last,busTick=0;
function frame(nowMs){const t=nowMs/1000,dt=Math.min(.05,Math.max(0,t-last));last=t;
 if(ui.holdUntil&&t>ui.holdUntil){ui.holdUntil=0;ui.duration=0;$('#duration').value='0';setState(ui.then)}
 const mood=weatherMood(),T=mood?targetsFor(mood.state,mood.intensity,rec):tgt,look=ui.gaze||mood?.gaze;
 const pers=rec.personality,a=1-Math.exp(-dt*(3+pers.snappiness*16)),S=ST[mood?mood.state:ui.state];
 for(const k in NEUTRAL){let g=T[k];if(look&&(k==='gazeX'||k==='gazeY'))g=k==='gazeX'?look.x:look.y;cur[k]+=(g-cur[k])*a}
 const P={...cur,_glyph:T._glyph,_fx:mood?.fx||T._fx,_sweat:T._sweat,blink:0,winkL:0};
 applyMotion(P,S.m,T._eff,pers.energy,t);
 for(const m of mood?.motions??[])applyMotion(P,weatherMotion(m),T._eff,pers.energy,t);
 if(ui.alive){
  P.headY+=Math.sin(t*.35*TAU)*2.5;P.browY+=Math.sin(t*.35*TAU)*1.5;
  if(!S.noBlink&&pers.blinkRate>0){if(t>alive.nextBlink){alive.blinkAt=t;alive.nextBlink=t+(3+Math.random()*2.5)/pers.blinkRate;if(Math.random()<.15)alive.nextBlink=t+.35}
   const bp=(t-alive.blinkAt)/.13;if(bp>=0&&bp<=1)P.blink=Math.sin(bp*Math.PI)}
  if(!ui.gaze&&pers.restless>0){if(t>alive.sacAt){alive.sx=(Math.random()-.5)*.3;alive.sy=(Math.random()-.5)*.2;alive.sacAt=t+(1.2+Math.random()*2.3)/(.3+pers.restless)}
   if(t>alive.lookAt){alive.lx=(Math.random()-.5)*1.4;alive.ly=(Math.random()-.5)*.8;alive.lookUntil=t+.9;alive.lookAt=t+(6+Math.random()*6)/(.2+pers.restless)}
   const look=t<alive.lookUntil&&ui.state==='neutral'?1:0;alive.csx+=((alive.sx+alive.lx*look)-alive.csx)*Math.min(1,dt*18);alive.csy+=((alive.sy+alive.ly*look)-alive.csy)*Math.min(1,dt*18);
   P.gazeX+=alive.csx*pers.restless;P.gazeY+=alive.csy*pers.restless}}
 for(let i=gest.length-1;i>=0;i--){const g=gest[i],p=(t-g.start)/g.dur;if(p>=1){gest.splice(i,1);continue}if(p>=0)applyGesture(P,g.g,p)}
 if(ui.talking){if(t>alive.talkAt){alive.tv=Math.random()<.18?0:.15+Math.random()*.6;alive.talkAt=t+.07+Math.random()*.08}alive.ctv+=(alive.tv-alive.ctv)*Math.min(1,dt*25);P.mouthOpen+=alive.ctv}
 else alive.ctv=0;
 P.gazeX=clamp(P.gazeX,-1,1);P.gazeY=clamp(P.gazeY,-1,1);P.lidTop=clamp(P.lidTop,0,1);P.mouthOpen=clamp(P.mouthOpen,0,1);
 const S2=Math.round(mc.clientWidth*dpr)||960;if(mc.width!==S2){mc.width=S2;mc.height=S2}
 drawFace(mctx,mc.width,rec,P,t,{overlay:ui.overlay,sky:hasWeather(rec)?previewSky():null});drawCaption(mctx,mc.width,rec,ui.caption);
 frames++;if(t-fpsT>1){$('#fps').textContent=Math.round(frames/(t-fpsT))+' fps (browser)';frames=0;fpsT=t}
 if(++busTick%4===0){const keys=Object.keys(NEUTRAL);busRows.forEach((r,i)=>{const k=keys[i],[lo,hi]=RANGE[k],z=clamp((NEUTRAL[k]-lo)/(hi-lo),0,1),v=clamp((P[k]-lo)/(hi-lo),0,1),bar=r.querySelector('i');bar.style.left=(Math.min(z,v)*100)+'%';bar.style.width=(Math.abs(v-z)*100)+'%';r.querySelector('code').textContent=P[k].toFixed(2)})}
 requestAnimationFrame(frame)}

restore();
// /lab#<id> opens that character, as the app's "Open in the Character Lab" does.
{const id=decodeURIComponent(location.hash.slice(1));if(PRESETS[id]){recId=id;rec=clone(PRESETS[id])}}
syncControls();setState(ui.state,ui.intensity,ui.alias);poll();
(document.fonts&&document.fonts.ready?document.fonts.ready:Promise.resolve()).then(redrawThumbs);
requestAnimationFrame(frame);
