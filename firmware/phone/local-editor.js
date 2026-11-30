const localDialog=el('localEditor'), localForm=el('localForm');
const localError=el('localError');
let editingId=0,editingRevision=0,readRows;
const artKinds=['portrait','background'];
const stagedArt=new Map(),editorPictures=new Map();
let artSession=0,savingLocal=false,croppingLocal=false;
function clearEditorArt(){
 ++artSession;stagedArt.clear();
 for(const picture of editorPictures.values())URL.revokeObjectURL(picture.url);
 editorPictures.clear();
 for(const kind of artKinds){
  const preview=el(kind+'Preview');preview.hidden=true;preview.removeAttribute('src');
  el(kind+'File').value='';el(kind+'Reframe').hidden=true;
 }
}
function showEditorImage(kind,blob){
 const previous=editorPictures.get(kind),url=URL.createObjectURL(blob);
 editorPictures.set(kind,{blob,url});el(kind+'Reframe').hidden=false;
 const preview=el(kind+'Preview');preview.src=url;preview.hidden=false;
 if(previous)URL.revokeObjectURL(previous.url);
}
async function loadEditorImage(id,kind,sourceKind,session){
 try{
  const response=await requestSetup('/avatar/saved?id='+id+'&kind='+sourceKind,{cache:'no-store'});
  if(!response.ok)return;
  const blob=await response.blob();
  if(session===artSession && !stagedArt.has(kind))showEditorImage(kind,blob);
 }catch{}
}
async function frameLocal(kind,file,saved){
 const session=artSession;
 if(!file || savingLocal || croppingLocal)return;
 croppingLocal=true;el('localSave').disabled=true;
 try{
  const blob=await cropArtwork(file,kind,localDialog,saved);
  if(blob && session===artSession){stagedArt.set(kind,blob);showEditorImage(kind,blob);localError.textContent='';}
 }catch(error){localError.textContent=error.message}
 finally{croppingLocal=false;el('localSave').disabled=false;}
}
for(const kind of artKinds){
 el(kind+'Reframe').onclick=()=>frameLocal(kind,editorPictures.get(kind)?.blob,true);
 el(kind+'File').onchange=e=>{
  const input=e.target,file=input.files[0];input.value='';
  return frameLocal(kind,file,false);
 };
}
localDialog.oncancel=e=>{
 if(savingLocal || croppingLocal)e.preventDefault();
 if(croppingLocal && el('crop').open)el('crop').close('cancel');
};
localDialog.onclose=e=>{if(e.target===localDialog && !localDialog.open)clearEditorArt()};
function openEditor(file,id,revision){
 if(file?.format!=='questwheel.character'||file.version!==1 || !Array.isArray(file.scores)||file.scores.length!==6)throw Error({{js:Check the character file.}});
 if(file.modifiers!==undefined && (!file.modifiers || typeof file.modifiers!=='object' || Array.isArray(file.modifiers)))throw Error({{js:Check the character file.}});
 if(file.slots!==undefined && (!Array.isArray(file.slots)||file.slots.length>9))throw Error({{js:Check the character file.}});
 if(!localDialog.open){
  clearEditorArt();
  const row=state.library?.find(item=>item[2]===id);
  el('localArt').hidden=!artwork;
  el('portraitFile').parentElement.hidden=!portraitEditing;
  if(artwork && row){
   if(row[7] || (row[3] && row[5]))loadEditorImage(id,'portrait',row[7]?'portrait':'icon',artSession);
   if(row[4])loadEditorImage(id,'background','background',artSession);
  }
 }
 editingId=id;editingRevision=revision;localError.textContent='';
 el('localTitle').textContent=revision?{{js:Edit character}}:{{js:Create character}};
 readRows=characterFields(el('localFields'),file);
 if(!localDialog.open)localDialog.showModal();
}
function randomId(){let id;do{id=crypto.getRandomValues(new Uint32Array(1))[0]|0x80000000;id>>>=0;}while(state.library?.some(row=>row[2]===id));return id;}
async function getFile(id){
 const res=await requestSetup('/local/file?id='+id);if(!res.ok)throw Error(await res.text());return res.json();
}
async function editLocal(id){try{const {file,revision}=await getFile(id);openEditor(file,id,revision)}catch(e){placeMessage(id);message.textContent=e.message}}
async function exportLocal(id){
 try{const {file}=await getFile(id);downloadCharacter(file);}
 catch(e){placeMessage(id);message.textContent=e.message}
}
el('newLocal').onclick=()=>openEditor(blankCharacter(),randomId(),0);
el('importLocal').onclick=()=>{el('localUpload').value='';el('localUpload').click()};
const localModifierKeys=new Set(modifierNames.map(slug));
const importStatus=el('localImportStatus');
el('localUpload').onchange=async e=>{
 const attachment=e.target.files[0];
 if(!attachment)return;
 const replacing=localDialog.open;
 const feedback=replacing?localError:importStatus;
 feedback.hidden=false;
 feedback.textContent={{js:Reading character file…}};
 try{
  if(attachment.size>16384)throw Error({{js:Check the character file.}});
  let text;
  try{
   text=await new Promise((resolve,reject)=>{
    const reader=new FileReader();
    reader.onload=()=>resolve(reader.result);
    reader.onerror=reader.onabort=()=>reject(Error());
    reader.readAsText(attachment);
   });
  }catch{throw Error({{js:Save the file on this phone or computer, then choose it again.}})}
  let file;
  try{file=JSON.parse(text.replace(/^\uFEFF/,''))}
  catch{throw Error({{js:Choose a Questwheel character JSON file.}})}
  const problem=characterProblem(file,localModifierKeys);
  if(problem)throw Error(problem);
  openEditor(file,replacing?editingId:randomId(),replacing?editingRevision:0);
  feedback.textContent='';importStatus.hidden=true;
 }catch(error){
  feedback.textContent=error.message;
  if(!replacing)feedback.focus();
 }
};
el('replaceFile').onclick=()=>el('importLocal').click();
el('localCancel').onclick=()=>{if(!savingLocal && !croppingLocal)localDialog.close()};
localForm.onsubmit=async e=>{
 e.preventDefault();
 if(savingLocal || croppingLocal)return;
 if(stagedArt.size && artBusy){localError.textContent={{js:Finish editing the current image first.}};return;}
 const id=editingId,withArt=stagedArt.size>0;
 savingLocal=true;localForm.inert=true;
 if(withArt)setArtBusy(true);
 let committed=false;
 try{
  localError.textContent='';
  const body=JSON.stringify({id,revision:editingRevision,file:readRows()});
  const result=await requestSetup('/local/file',{method:'POST',headers:{'Content-Type':'application/json'},body});
  if(!result.ok)throw Error(await result.text());
  const receipt=await result.json();
  if(receipt.id!==id || !receipt.revision)throw Error({{js:Reconnect to the dial and try again.}});
  editingRevision=receipt.revision;committed=true;
  for(const [kind,blob] of stagedArt){
   await sendArt(id,blob,kind);stagedArt.delete(kind);
  }
  localDialog.close();
  await update();
  const entry=root.querySelector('details[data-character="'+id+'"]');
  if(entry){entry.open=true;entry.querySelector('summary').focus();}
  placeMessage(id);message.textContent={{js:Character saved.}};
 }catch(error){
  const detail=error instanceof TypeError?{{js:Reconnect to the dial and try again.}}:error.message;
  localError.textContent=committed?{{js:Character saved. Choose Save character again to retry the remaining artwork.}}+' '+detail:detail;
 }finally{
  if(withArt)setArtBusy(false);
  savingLocal=false;localForm.inert=false;
 }
};
