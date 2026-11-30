const localDialog=el('localEditor'), localForm=el('localForm');
const localError=el('localError');
let editingId=0,editingRevision=0,readRows;
function openEditor(file,id,revision){
 if(file?.format!=='questwheel.character'||file.version!==1 || !Array.isArray(file.scores)||file.scores.length!==6)throw Error({{js:Check the character file.}});
 if(file.modifiers!==undefined && (!file.modifiers || typeof file.modifiers!=='object' || Array.isArray(file.modifiers)))throw Error({{js:Check the character file.}});
 if(file.slots!==undefined && (!Array.isArray(file.slots)||file.slots.length>9))throw Error({{js:Check the character file.}});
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
el('localCancel').onclick=()=>localDialog.close();
localForm.onsubmit=async e=>{
 e.preventDefault();const save=el('localSave');if(save.disabled)return;save.disabled=true;
 try{const file=readRows(),body=JSON.stringify({id:editingId,revision:editingRevision,file});
 const r=await requestSetup('/local/file',{method:'POST',headers:{'Content-Type':'application/json'},body});
 if(!r.ok)throw Error(await r.text());localDialog.close();await update();placeMessage(editingId);message.textContent={{js:Character saved.}};}
 catch(error){localError.textContent=error instanceof TypeError?{{js:Reconnect to the dial and try again.}}:error.message}finally{save.disabled=false}
};
