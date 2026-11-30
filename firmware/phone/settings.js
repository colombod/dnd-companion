function mountSettings(root, requestSetup, lang, reload, artwork = true, portraitEditing = true) {
let stopped=false;
const el=id=>root.querySelector("#"+id);let state={},first=true,requestNumber=0,wifiBusy=false;const last={};
const make=(tag,text)=>{const n=document.createElement(tag);n.textContent=text;return n};
const btn=(title,fn)=>{const b=make('button',title);b.type='button';b.onclick=fn;return b};
function changed(key,value){const str=JSON.stringify(value);if(last[key]===str)return false;last[key]=str;return true}
const message=el('message');
let messageOwner=0;
function placeMessage(id=0){
 messageOwner=Number(id)||0;
 const entry=root.querySelector('details[data-character="'+messageOwner+'"]');
 if(entry && entry.open)entry.insertBefore(message,entry.querySelector('.remove-character'));
 else el('messageHome').append(message);
}
async function post(path,fields={},owner=fields.id){placeMessage(owner);try{const r=await requestSetup(path,{method:'POST',body:new URLSearchParams(fields)});
el('message').textContent=await r.text();await update();return r.ok}catch{el('message').textContent={{js:Reconnect to the dial and try again.}};return false}}
function setArtBusy(busy){
 artBusy=busy;
 language.disabled=busy || changingLanguage || waitingPhotos.size>0;
 for(const control of root.querySelectorAll('[data-artwork],#addPhoto,#addReframe,#clearAddArt'))control.disabled=busy;
}
function artButton(label,action){const control=btn(label,action);control.dataset.artwork='';control.disabled=artBusy;return control}
function edit(id,name){el('editId').value=id;el('editName').textContent=name;el('editURL').value='https://www.dndbeyond.com/characters/'+id;el('editor').showModal()}
// Read visible artwork one JPEG at a time; the dial has one USB image snapshot.
const previewUrls=new Set();
let previewQueue=Promise.resolve(),previewObserver;
function clearPreviews(){
 previewObserver?.disconnect();
 for(const url of previewUrls)URL.revokeObjectURL(url);
 previewUrls.clear();
}
function previewImage(entry,frame,id,kind,onResult){
 if(frame.dataset.started)return;
 frame.dataset.started='1';
 previewQueue=previewQueue.then(async()=>{
  if(stopped || !entry.isConnected)return;
  let url;
  try{
   const response=await requestSetup('/avatar/saved?id='+id+'&kind='+kind,{cache:'no-store'});
   if(!response.ok)throw Error();
   const blob=await response.blob();
   if(stopped || !entry.isConnected)return;
   url=URL.createObjectURL(blob);previewUrls.add(url);frame.src=url;
   await frame.decode();
   if(stopped || !entry.isConnected)return;
   frame.hidden=false;
   const sample=entry.querySelector(kind==='background'?'.background-sample':'.portrait-sample');
   if(sample){sample.src=url;sample.hidden=false;}
   delete frame.dataset.failed;
  }catch{
   if(url){URL.revokeObjectURL(url);previewUrls.delete(url);}
   delete frame.dataset.started;frame.dataset.failed='1';
  }
  if(!stopped && entry.isConnected)onResult();
 });
}
function artworkImage(parent,kind){
 const image=document.createElement('img');image.className=kind;image.alt='';image.hidden=true;parent.append(image);return image;
}
/* local-character-editor */
function renderLibrary(s){
 const library=el('library');
 const expanded=new Set(Array.from(library.querySelectorAll('details[open]'),item=>item.dataset.character));
 const focused=document.activeElement,focusRow=focused?.closest('[data-character]')?.dataset.character;
 const focusText=focusRow && focused.tagName==='BUTTON'?focused.textContent:null;
 clearPreviews();
 const visible=new Map();
 const observer=typeof IntersectionObserver==='function'?new IntersectionObserver(items=>{
  for(const {target,isIntersecting} of items)if(isIntersecting){
   observer.unobserve(target);visible.get(target)?.();visible.delete(target);
  }
 }):null;
 previewObserver=observer;
 const rows=s.library.map(([name,detail,id,hasAvatar,background,cached,source,customPortrait,isLocal])=>{
  const li=document.createElement('li'),entry=document.createElement('details'),summary=document.createElement('summary');
  entry.dataset.character=String(id);entry.open=expanded.has(String(id));li.append(entry);
  const seal=make('span','');seal.className='character-seal';seal.setAttribute('aria-hidden','true');
  const backdrop=artworkImage(seal,'seal-background');
  const face=make('span',Array.from(name.trim())[0]||'·');face.className='seal-face';seal.append(face);
  const portrait=artworkImage(face,'seal-portrait');
  const heading=make('span','');heading.className='character-name';heading.append(make('strong',name),make('small',detail));
  if(artwork && id){
   const hint=make('span',{{js:Edit artwork}});hint.className='art-hint';heading.append(hint);
  }
  summary.append(seal,heading);entry.append(summary);
  const retry=btn({{js:Retry artwork preview}},()=>previews());
  retry.className='text-action';retry.hidden=true;entry.append(retry);
  const hint=heading.querySelector('.art-hint');
  const showResult=()=>{
   const failed=!!(portrait.dataset.failed || backdrop.dataset.failed);
   retry.hidden=!failed;
   if(hint)hint.textContent=failed?{{js:Preview unavailable}}:{{js:Edit artwork}};
  };
  const previews=()=>{
   if(!artwork || !portraitEditing || !id)return;
   if(customPortrait || (cached && hasAvatar && s.artworkRevision!==undefined))
    previewImage(entry,portrait,id,customPortrait?'portrait':'icon',showResult);
   if(background)previewImage(entry,backdrop,id,'background',showResult);
  };
  entry.addEventListener('toggle',()=>{
   if(messageOwner===id)placeMessage(messageOwner);
   if(entry.open)previews();
  });
  if(observer){visible.set(summary,previews);observer.observe(summary);}
  else queueMicrotask(previews);
  if(!id)return li;
  const actions=make('div','');actions.className='character-actions';
  const manage=btn({{js:Edit link}},()=>edit(id,name));
  const check=btn({{js:Check for sheet update}},()=>post('/character',{link:'https://www.dndbeyond.com/characters/'+id},id));
  if(isLocal)actions.append(btn({{js:Edit character}},()=>editLocal(id)),btn({{js:Export character file}},()=>exportLocal(id)));
  else if(s.beyond!==false)actions.append(check,manage);
  entry.append(actions);
  if(artwork){
   const layers=make('div','');layers.className='art-layers';entry.append(layers);
   const group=(title,sourceLabel)=>{
    const field=document.createElement('fieldset');field.append(make('legend',title));
    if(sourceLabel)field.append(make('small',sourceLabel));layers.append(field);return field;
   };
   const portraitTools=group({{js:Portrait}},customPortrait?{{js:Custom portrait}}:hasAvatar?{{js:D&D Beyond portrait}}:{{js:Character initial}});
   artworkImage(portraitTools,'portrait-sample');
   if(portraitEditing){
    portraitTools.append(artButton(customPortrait?{{js:Replace portrait}}:{{js:Upload portrait}},()=>chooseArtwork(id,'portrait')));
    if(customPortrait || (hasAvatar && cached))
     portraitTools.append(artButton({{js:Reframe portrait}},()=>editSaved(id,'portrait',customPortrait?'portrait':'icon')));
    if(customPortrait){
     const reset=artButton(hasAvatar?{{js:Use D&D Beyond portrait}}:{{js:Use character initial}},()=>{
      if(confirm({{js:Remove the custom portrait for }}+name+'?')){
       tried.delete(id+'/'+source);post('/avatar/restore-portrait',{id});
      }
     });reset.className='text-action';portraitTools.append(reset);
    }
   }
   if(s.beyond!==false && hasAvatar && !customPortrait)portraitTools.append(artButton({{js:Refresh profile icon}},()=>remoteArt(id,source)));
   const back=group({{js:Background}},background?{{js:Custom background}}:{{js:Dial illustration}});
   artworkImage(back,'background-sample');
   if(failedPhotos.has(id))back.append(artButton({{js:Retry background upload}},()=>{
    waitingPhotos.set(id,failedPhotos.get(id));failedPhotos.delete(id);processArt(state);
   }));
   back.append(artButton(background?{{js:Replace background}}:{{js:Upload background}},()=>chooseArtwork(id,'background')));
   if(background){
    if(portraitEditing)back.append(artButton({{js:Reframe background}},()=>editSaved(id,'background')));
    const remove=artButton({{js:Remove background}},()=>{if(confirm({{js:Remove the background for }}+name+'?'))post('/avatar/reset',{id})});
    remove.className='text-action';back.append(remove);
   }
  }
  const remove=btn({{js:Remove character}},()=>{if(confirm({{js:Remove }}+name+{{js: from this dial?}}))post('/character/remove',{id})});
  remove.className='remove-character';entry.append(remove);return li;
 });
 if(library.contains(message))el('messageHome').append(message);
 library.replaceChildren(...rows);placeMessage(messageOwner);
 if(focusRow){
  const entry=rows.map(row=>row.firstElementChild).find(row=>row.dataset.character===focusRow);
  const destination=entry && (Array.from(entry.querySelectorAll('button')).find(b=>b.textContent===focusText)||entry.querySelector('summary'));
  destination?.focus({preventScroll:true});
 }
}
async function update(){const request=++requestNumber;try{const r=await requestSetup('/status',{cache:'no-store'});if(!r.ok)throw Error();const s=await r.json();if(stopped || request!==requestNumber)return;state=s;
for(const [id,,finished] of s.jobs){
 if(finished && !s.library.some(row=>row[2]===Number(id)))waitingPhotos.delete(Number(id));
}
for(const id of failedPhotos.keys())if(!s.library.some(row=>row[2]===id))failedPhotos.delete(id);
const artworkPending=artBusy || waitingPhotos.size>0 || !!root.querySelector("dialog[open]");
language.disabled=changingLanguage || artworkPending;
if(s.language && s.language!==lang && !language.disabled){reload(s.language);return}
el('localActions').hidden=s.localFiles!==1;el('add-panel').hidden=s.beyond===false;
el('add-panel').querySelector('summary').textContent=s.localFiles?{{js:Import from D&D Beyond}}:{{js:Add character}};
el('wifi').dataset.online=String(!!s.online);
el('wifi').textContent=s.online?{{js:Connected to }}+s.network:s.localFiles?{{js:Dial offline. Local characters are available.}}:{{js:Dial offline. Choose table Wi-Fi to fetch sheets.}};
el('netmsg').textContent=s.networkMessage||'';if(first){el('network').open=!s.online && !s.localFiles;root.classList.toggle('needs-network',!s.online && !s.localFiles);
if(!s.online && !s.localFiles)root.insertBefore(root.querySelector('.setup-sidebar'),root.querySelector('.characters'));
el('add-panel').open=!s.library.length && !s.localFiles;first=false}
if(changed('pickerArt',s.pickerArt))el('pickerArt').value=s.pickerArt;
if(changed('library',[s.library,s.artworkRevision]))renderLibrary(s);
if(changed('jobs',s.jobs))el('jobs').replaceChildren(...s.jobs.map(([id,msg])=>make('li',id+' · '+msg)));
el('join').disabled=wifiBusy||s.enabled===false|| (!!s.connecting&&!s.automaticJoin);el('store').disabled=wifiBusy;
if(changed('saved',[s.saved,s.connecting||'',s.enabled,s.automaticJoin,wifiBusy]))el('saved').replaceChildren(...s.saved.map(ssid=>{const li=make('li',ssid);
const connect=btn({{js:Connect saved}},()=>wifiPost('/wifi',{ssid,reuse:'1'}));
connect.disabled=wifiBusy||s.enabled===false|| (!!s.connecting&&!s.automaticJoin);
const forget=btn({{js:Forget}},()=>{
 const yes=btn({{js:Forget network}},()=>wifiPost('/wifi/forget',{ssid}));
 const no=btn({{js:Cancel}},()=>li.replaceChildren(ssid,document.createElement('br'),connect,forget));
 li.replaceChildren(make('span',{{js:Forget }}+ssid+{{js: on this dial?}}),document.createElement('br'),yes,no);
});
forget.disabled=wifiBusy;
li.append(document.createElement('br'),connect,forget);return li}));
if(changed('nearby',s.nearby)){const select=el('nearby'),prev=select.value;select.replaceChildren(new Option({{js:Enter another network…}},''),
...s.nearby.map(([name,signal,locked])=>new Option(name+(locked?'':{{js: (open)}}),name)));select.value=prev;el('manual').hidden=!!select.value}
el('scan').disabled=s.enabled===false||wifiBusy||s.scanning||!!s.connecting;el('scan').textContent=s.scanning?{{js:Scanning…}}:{{js:Scan nearby networks}};
el('review').hidden=!s.review;if(s.review){el('before').textContent={{js:On your dial: }}+s.review.before;el('after').textContent={{js:From Beyond: }}+s.review.after;el('revision').textContent=s.review.revision?{{js:Source updated }}+s.review.revision:''}
processArt(s);
}catch{
 if(stopped || request!==requestNumber)return;
 const status=el('wifi');status.dataset.online='false';status.textContent={{js:Reconnect to the dial and try again.}};
}}
async function wifiPost(path,fields={}){
 if(wifiBusy)return false;
 wifiBusy=true;++requestNumber;
 const feedback=el('wifiAction');feedback.textContent={{js:Working…}};
 for(const b of el('network').querySelectorAll('button'))b.disabled=true;
 try{
  const r=await requestSetup(path,{method:'POST',body:new URLSearchParams(fields)});
  feedback.textContent=await r.text();return r.ok;
 }catch{feedback.textContent={{js:Reconnect to the dial and try again.}};return false}
 finally{wifiBusy=false;delete last.saved;await update()}
}
const waitingPhotos=new Map(), failedPhotos=new Map(), tried=new Set();let photoTarget,artBusy=false;
function chooseArtwork(id,kind){photoTarget={id,kind};el('choosePhoto').value='';el('choosePhoto').click()}
async function loadImage(file){
 if(!file||file.size>16*1024*1024)throw Error({{js:Choose an image under 16 MiB.}});
 const image=new Image(),url=URL.createObjectURL(file);
 try{image.src=url;await image.decode();return image}finally{URL.revokeObjectURL(url)}
}
function drawCrop(canvas,img,zoom,x,y){
 const side=canvas.width,span=Math.min(img.width,img.height)/zoom;
 const left=Math.max(0,Math.min(img.width-span,x-span/2)),top=Math.max(0,Math.min(img.height-span,y-span/2));
 const ctx=canvas.getContext('2d');ctx.fillStyle='#111521';ctx.fillRect(0,0,side,side);
 ctx.drawImage(img,left,top,span,span,0,0,side,side);
 return [left+span/2,top+span/2];
}
async function jpeg(canvas,limit){
 for(const quality of [.86,.76,.66,.54,.42,.30,.20,.12,.06]){
 const blob=await new Promise(resolve=>canvas.toBlob(resolve,'image/jpeg',quality));if(blob&&blob.size<=limit)return blob}
 throw Error({{js:Image could not fit the dial.}});
}
async function cropArtwork(file,kind,host,saved=false){
 const frame=await prepareFrame(file,kind,saved);
 const img=await loadImage(frame.source),dialog=el('crop'),canvas=el('preview'),zoom=el('zoom');
 const portrait=kind==='portrait';
 canvas.width=canvas.height=portrait?128:360;
 el('cropTitle').textContent=portrait?{{js:Crop portrait}}:{{js:Crop background}};
 el('cropHint').textContent={{js:Drag to move the picture. You can adjust this framing again later.}};
 let x=img.width*frame.x,y=img.height*frame.y,prev=null;
 zoom.value=frame.zoom;function draw(){[x,y]=drawCrop(canvas,img,Number(zoom.value),x,y)}draw();
 zoom.oninput=draw;
 canvas.onkeydown=e=>{
  const directions={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]};
  if(!directions[e.key])return;e.preventDefault();
  const step=Math.min(img.width,img.height)/Number(zoom.value)/32;
  x+=step*directions[e.key][0];y+=step*directions[e.key][1];draw();
 };
 canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);prev=[e.clientX,e.clientY]};
 canvas.onpointermove=e=>{if(!prev)return;const ratio=Math.min(img.width,img.height)/zoom.value/canvas.getBoundingClientRect().width;
 x+=(prev[0]-e.clientX)*ratio;y+=(prev[1]-e.clientY)*ratio;prev=[e.clientX,e.clientY];draw()};
 canvas.onpointerup=canvas.onpointercancel=()=>{prev=null};
 // Keep the editor and the crop in one native modal for touch and keyboard focus.
 const parent=dialog.parentNode;
 if(host){host.append(dialog);localForm.hidden=true;}
 let accepted;
 try{accepted=await new Promise(resolve=>{
 dialog.onclose=()=>resolve(dialog.returnValue==='save');
 el('useCrop').onclick=()=>dialog.close('save');el('cancelCrop').onclick=()=>dialog.close('cancel');
 dialog.returnValue='';
 if(host){dialog.show();canvas.focus();}else dialog.showModal();
 });}finally{
  if(host){parent.append(dialog);localForm.hidden=false;el(kind+'File').focus();}
 }
 if(!accepted)return null;
 return finishFrame(canvas,{source:frame.source,zoom:Number(zoom.value),x:x/img.width,y:y/img.height},kind);
}
async function sendArt(id,blob,kind,source=0){
 placeMessage(id);message.textContent={{js:Saving artwork…}};
 const body=new FormData();body.append('image',blob,kind+'.jpg');
 const r=await requestSetup('/avatar?id='+id+'&kind='+kind+'&source='+source,{method:'POST',body});
 if(!r.ok)throw Error(await r.text());
 if(kind==='background')failedPhotos.delete(id);
 delete last.library;el('message').textContent=kind==='portrait'?{{js:Custom portrait saved.}}:kind==='icon'?{{js:Profile icon saved.}}:{{js:Background saved on the dial.}};
}
async function remoteArt(id,source){if(artBusy || stopped)return;setArtBusy(true);tried.add(id+'/'+source);placeMessage(id);el('message').textContent={{js:Fetching profile icon…}};
 try{const base='/avatar/source?id='+id+'&source='+source;let size=0;for(let poll=0;poll<100 && !stopped;poll++){const r=await requestSetup(base,{cache:'no-store'});if(r.status===202){await new Promise(res=>setTimeout(res,600));continue}if(!r.ok)throw Error(await r.text());size=Number(await r.text());break}
 if(!size||size>4194304)throw Error({{js:Profile icon unavailable.}});const parts=[];
 for(let offset=0;offset<size && !stopped;){const r=await requestSetup(base+'&offset='+offset,{cache:'no-store'});if(r.status!==200)throw Error({{js:Icon transfer interrupted}});const part=await r.blob();if(!part.size)throw Error({{js:Icon transfer interrupted}});parts.push(part);offset+=part.size}
 if(stopped)return;
 const frame=await prepareFrame(new Blob(parts),'portrait',false),img=await loadImage(frame.source);
 const canvas=document.createElement('canvas');canvas.width=canvas.height=128;
 drawCrop(canvas,img,1,img.width/2,img.height/2);await sendArt(id,await finishFrame(canvas,frame,'portrait'),'icon',source);
 }catch(e){el('message').textContent=e.message}finally{setArtBusy(false)}}
async function processArt(s){if(stopped || !artwork || artBusy)return;for(const [name,detail,id,hasAvatar,background,cached,source,customPortrait] of s.library){
 if(waitingPhotos.has(id)){
  const blob=waitingPhotos.get(id);waitingPhotos.delete(id);setArtBusy(true);
  try{await sendArt(id,blob,'background');}
  catch(error){failedPhotos.set(id,blob);delete last.library;message.textContent=error.message;}
  finally{setArtBusy(false);}
  return;
 }
 if(s.beyond!==false&&!customPortrait&&s.online&&hasAvatar&&!cached&&!tried.has(id+'/'+source)){remoteArt(id,source);return;}}}
async function editArtwork(id,kind,getImage,saved=false){
 if(artBusy || stopped)return;
 placeMessage(id);setArtBusy(true);
 try{
  const file=await getImage();
  if(stopped)return;
  const blob=await cropArtwork(file,kind,null,saved);
  if(blob && !stopped)await sendArt(id,blob,kind);
 }catch(err){el('message').textContent=err.message}
 finally{setArtBusy(false);if(!stopped)await update()}
}
async function savedPicture(id,kind){
 const response=await requestSetup('/avatar/saved?id='+id+'&kind='+kind,{cache:'no-store'});
 if(!response.ok)throw Error({{js:Saved artwork unavailable.}});
 return response.blob();
}
function editSaved(id,kind,sourceKind=kind){
 return editArtwork(id,kind,()=>savedPicture(id,sourceKind),true);
}
el('choosePhoto').onchange=e=>{
 const file=e.target.files[0];if(file && photoTarget)editArtwork(photoTarget.id,photoTarget.kind,()=>file);
};
const language=el('language');let changingLanguage=false;
language.value=lang;
language.onchange=async ()=>{
 const wanted=language.value;changingLanguage=true;language.disabled=true;
 try{
  const response=await requestSetup('/language',{method:'POST',body:new URLSearchParams({language:wanted})});
  if(response.ok){reload(wanted);return}
  el('message').textContent=await response.text();
 }catch{el('message').textContent={{js:Reconnect to the dial and try again.}}}
 language.value=lang;changingLanguage=false;language.disabled=false;
};
el('pickerArt').onchange=async e=>{if(!await post('/picker/art',{mode:e.target.value}))el('pickerArt').value=state.pickerArt};
let addBackground=null;
function setAddBackground(blob){
 const preview=el('addArtPreview');
 if(preview.hasAttribute('src'))URL.revokeObjectURL(preview.src);
 preview.removeAttribute('src');addBackground=blob;
 if(blob)preview.src=URL.createObjectURL(blob);
 el('addArtDraft').hidden=!blob;
}
el('clearAddArt').onclick=()=>setAddBackground(null);
async function frameAddBackground(file,saved){
 if(!file || artBusy || stopped)return;
 setArtBusy(true);el('addLinks').disabled=true;el('addPhoto').disabled=true;
 try{
  const crop=await cropArtwork(file,'background',null,saved);
  if(crop && !stopped)setAddBackground(crop);
 }catch(error){placeMessage();message.textContent=error.message}
 finally{setArtBusy(false);el('addLinks').disabled=false;el('addPhoto').disabled=false;}
}
el('addPhoto').onchange=e=>{
 const input=e.target,file=input.files[0];input.value='';
 return frameAddBackground(file,false);
};
el('addReframe').onclick=()=>frameAddBackground(addBackground,true);
el('add').onsubmit=async e=>{
 e.preventDefault();const link=e.target.elements.link.value.trim(),blob=addBackground;
 let id;
 if(blob){
  try{
   const u=new URL(link),match=u.pathname.match(/^\/characters\/(\d+)(?:\/[\w-]+)?\/?$/);
   if(!match || link.includes('\n') || u.protocol!=='https:' || !['www.dndbeyond.com','dndbeyond.com'].includes(u.host))throw Error();
   id=Number(match[1]);if(!id||id>4294967295)throw Error();
  }catch{placeMessage();message.textContent={{js:Add one link at a time when including a background.}};return;}
 }
 const form=el('add');if(form.inert)return;form.inert=true;
 try{
  if(await post('/character',{link})){
   if(blob)waitingPhotos.set(id,blob);
   setAddBackground(null);form.reset();await update();
  }
 }finally{form.inert=false;}
};
el('edit').onsubmit=async e=>{e.preventDefault();if(await post('/character/edit',new FormData(e.target)))el('editor').close()};
el('cancel').onclick=()=>el('editor').close();el('scan').onclick=()=>wifiPost('/wifi/scan');
el('nearby').onchange=()=>{el('manual').hidden=!!el('nearby').value;el('password').value=''};
el('show').onchange=()=>el('password').type=el('show').checked?'text':'password';
async function submitNetwork(path){const ssid=el('nearby').value||el('ssid').value,pass=el('password').value;
if(!ssid){el('ssid').focus();return}
if(await wifiPost(path,{ssid,pass,reuse:!pass&&(state.saved||[]).includes(ssid)?'1':'0'})){el('password').value='';el('show').checked=false;el('password').type='password'}};
el('connect').onsubmit=e=>{e.preventDefault();submitNetwork('/wifi')};
el('store').onclick=()=>submitNetwork('/wifi/save');
const decide=apply=>{if(state.review)post('/review',{id:state.review.ticket,apply})};
el('apply').onclick=()=>decide('1');el('keep').onclick=()=>decide('0');el('addPhoto').parentElement.hidden=!artwork;
update();
const timer=setInterval(update,2000);
return ()=>{
 stopped=true;clearPreviews();clearInterval(timer);waitingPhotos.clear();failedPhotos.clear();setAddBackground(null);
 for(const dialog of root.querySelectorAll('dialog[open]'))dialog.close('cancel');
};
}
