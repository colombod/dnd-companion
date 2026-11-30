// The form and file picker edit the same portable object. Unknown optional fields survive an edit.
const abilityNames=['Strength','Dexterity','Constitution','Intelligence','Wisdom','Charisma'];
const skillNames=['Acrobatics','Animal Handling','Arcana','Athletics','Deception','History','Insight','Intimidation','Investigation','Medicine','Nature','Perception','Performance','Persuasion','Religion','Sleight of Hand','Stealth','Survival'];
const modifierNames=[...skillNames,...abilityNames.map(a=>a+' check'),...abilityNames.map(a=>a+' save')];
const abilityLabels=[{{js:Strength}},{{js:Dexterity}},{{js:Constitution}},{{js:Intelligence}},{{js:Wisdom}},{{js:Charisma}}];
const modifierLabels=[{{js:Acrobatics}},{{js:Animal Handling}},{{js:Arcana}},{{js:Athletics}},{{js:Deception}},{{js:History}},{{js:Insight}},{{js:Intimidation}},{{js:Investigation}},{{js:Medicine}},{{js:Nature}},{{js:Perception}},{{js:Performance}},{{js:Persuasion}},{{js:Religion}},{{js:Sleight of Hand}},{{js:Stealth}},{{js:Survival}},...abilityLabels.map(a=>a+' · '+{{js:Checks}}),...abilityLabels.map(a=>a+' · '+{{js:Saves}})];
const slug=s=>s.toLowerCase().replaceAll(' ','-');
const localDialog=el('localEditor'), localForm=el('localForm');
const localError=el('localError');
let editingId=0,editingRevision=0,sourceFile,readRows;
function input(parent,title,value,type='text',bounds={}) {
 const label=make('label',title),field=document.createElement('input');
 field.type=type;field.value=value??'';Object.assign(field,bounds);label.append(field);parent.append(label);return field;
}
function listFields(key,title,columns,limit){
 const group=document.createElement('details'),rows=make('div','');
 group.append(make('summary',title),rows);el('localFields').append(group);
 const readers=new Map();
 const reserved=new Set(key==='resources'?(sourceFile.resources??[]).map(row=>row.id):[]);
 function add(original={}){
  if(readers.size>=limit)return;
  const row=document.createElement('fieldset');rows.append(row);
  const fields=columns.map(([key,title,min,max])=>input(row,title,original[key],min===undefined?'text':'number',
    min===undefined?{required:true,maxLength:key==='damage'?24:60}:{required:true,min,max,step:1}));
  row.append(btn({{js:Remove}},()=>{row.remove();readers.delete(row)}));
  // A resource ID identifies the same counter even after its row moves or its name changes.
  let id=original.id;
  if(key==='resources' && !id){do{id=crypto.getRandomValues(new Uint16Array(1))[0]}while(!id||reserved.has(id));reserved.add(id);}
  readers.set(row,()=>{const next={...original};columns.forEach(([k,t,min],i)=>next[k]=min===undefined?fields[i].value.trim():fields[i].valueAsNumber);
   if(key==='resources')next.id=id;return next;});
 }
 group.append(btn({{js:Add row}},()=>add()));
 const values=sourceFile[key]??[];
 if(!Array.isArray(values) || values.length>limit)throw Error({{js:Check the character file.}});
 for(const item of values)add(item);
 return ()=>Array.from(readers.values(),read=>read());
}
function openEditor(file,id,revision){
 if(file?.format!=='questwheel.character'||file.version!==1 || !Array.isArray(file.scores)||file.scores.length!==6)throw Error({{js:Check the character file.}});
 if(file.modifiers!==undefined && (!file.modifiers || typeof file.modifiers!=='object' || Array.isArray(file.modifiers)))throw Error({{js:Check the character file.}});
 if(file.slots!==undefined && (!Array.isArray(file.slots)||file.slots.length>9))throw Error({{js:Check the character file.}});
 editingId=id;editingRevision=revision;sourceFile=file;localError.textContent='';
 const fields=el('localFields');fields.replaceChildren();
 el('localTitle').textContent=revision?{{js:Edit character}}:{{js:Create character}};
 const name=input(fields,{{js:Character name}},file.name,'text',{required:true,maxLength:63});
 const cls=input(fields,{{js:Class}},file.class,'text',{maxLength:96});
 const level=input(fields,{{js:Level}},file.level,'number',{required:true,min:1,max:20});
 const hp=input(fields,{{js:Maximum HP}},file.maxHP,'number',{required:true,min:1,max:9999});
 const scores=document.createElement('fieldset');scores.append(make('legend',{{js:Ability scores}}));fields.append(scores);
 const abilities=abilityLabels.map((a,i)=>input(scores,a,file.scores[i],'number',{required:true,min:1,max:30}));
 const adjustments=document.createElement('details');adjustments.append(make('summary',{{js:Check and save totals}}),make('p',{{js:Leave blank to use the ability modifier.}}));fields.append(adjustments);
 const overrides=modifierNames.map((n,i)=>input(adjustments,modifierLabels[i],file.modifiers?.[slug(n)],'number',{min:-100,max:100}));
 const attacks=listFields('attacks',{{js:Attacks}},[['name',{{js:Name}}],['toHit',{{js:Attack bonus}},-100,100],['damage',{{js:Damage dice}}]],12);
 const spells=listFields('spells',{{js:Spells}},[['name',{{js:Name}}],['level',{{js:Spell level}},0,9]],12);
 const slotGroup=document.createElement('details');slotGroup.append(make('summary',{{js:Spell slot maximums}}));fields.append(slotGroup);
 const slots=Array.from({length:9},(_,i)=>input(slotGroup,{{js:Level}}+' '+(i+1),file.slots?.[i]??0,'number',{required:true,min:0,max:99}));
 const resources=listFields('resources',{{js:Limited uses in Pack}},[['name',{{js:Name}}],['uses',{{js:Starting uses}},0,9999]],10);
 readRows=()=>{
  const out={...sourceFile,name:name.value.trim(),level:level.valueAsNumber,maxHP:hp.valueAsNumber,scores:abilities.map(f=>f.valueAsNumber),attacks:attacks(),spells:spells(),slots:slots.map(f=>f.valueAsNumber),resources:resources()};
  if(cls.value.trim())out.class=cls.value.trim();else delete out.class;
  out.modifiers={...sourceFile.modifiers};
  overrides.forEach((field,i)=>{const key=slug(modifierNames[i]);if(field.value==='')delete out.modifiers[key];else out.modifiers[key]=field.valueAsNumber});
  for(const key of ['attacks','spells','resources']){
   if(!(key in sourceFile) && !out[key].length)delete out[key];
  }
  while(out.slots.length>(sourceFile.slots?.length??0) && out.slots.at(-1)===0)out.slots.pop();
  if(!('slots' in sourceFile) && !out.slots.length)delete out.slots;
  if(!('modifiers' in sourceFile) && !Object.keys(out.modifiers).length)delete out.modifiers;
  return out;
 };
 if(!localDialog.open)localDialog.showModal();
}
function randomId(){let id;do{id=crypto.getRandomValues(new Uint32Array(1))[0]|0x80000000;id>>>=0;}while(state.library?.some(row=>row[2]===id));return id;}
async function getFile(id){
 const res=await requestSetup('/local/file?id='+id);if(!res.ok)throw Error(await res.text());return res.json();
}
async function editLocal(id){try{const {file,revision}=await getFile(id);openEditor(file,id,revision)}catch(e){placeMessage(id);message.textContent=e.message}}
async function exportLocal(id){
 try{const {file}=await getFile(id);const url=URL.createObjectURL(new Blob([JSON.stringify(file,null,2)+'\n'],{type:'application/json'}));
 const anchor=document.createElement('a');anchor.href=url;anchor.download=(file.name||'character').replace(/[^\p{L}\p{N} _-]/gu,'_')+'.questwheel.json';anchor.click();setTimeout(()=>URL.revokeObjectURL(url),30000);}
 catch(e){placeMessage(id);message.textContent=e.message}
}
el('newLocal').onclick=()=>openEditor({format:'questwheel.character',version:1,name:'',level:1,maxHP:1,scores:[10,10,10,10,10,10]},randomId(),0);
el('importLocal').onclick=()=>{el('localUpload').value='';el('localUpload').click()};
el('localUpload').onchange=async e=>{
 try{const data=e.target.files[0];if(!data)return;if(data.size>16384)throw Error({{js:Check the character file.}});
 const file=JSON.parse(await data.text());
 const check=await requestSetup('/local/validate',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(file)});
 if(!check.ok)throw Error(await check.text());
 openEditor(file,localDialog.open?editingId:randomId(),localDialog.open?editingRevision:0);}
 catch(error){if(localDialog.open)localError.textContent=error.message;else {placeMessage();message.textContent=error.message}}
};
el('replaceFile').onclick=()=>el('importLocal').click();
el('localCancel').onclick=()=>localDialog.close();
localForm.onsubmit=async e=>{
 e.preventDefault();const save=el('localSave');if(save.disabled)return;save.disabled=true;
 try{const file=readRows(),body=JSON.stringify({id:editingId,revision:editingRevision,file});
 const r=await requestSetup('/local/file',{method:'POST',headers:{'Content-Type':'application/json'},body});
 if(!r.ok)throw Error(await r.text());localDialog.close();await update();placeMessage(editingId);message.textContent={{js:Character saved.}};}
 catch(error){localError.textContent=error.message}finally{save.disabled=false}
};
