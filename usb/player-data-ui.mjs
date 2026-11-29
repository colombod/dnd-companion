import {snapshot, identify, migration, seal, unseal, restore, maxArchive} from "./player-data.mjs";
import {digest} from "./factory.mjs";
import {openSetup} from "./setup-port.mjs";
import {readCompanion} from "./probe.mjs";

const el=id=>document.getElementById(id);
const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));

export function playerDataControls({withRom,lock,onReceipt}){
  const panel=el("player-data"),pass=el("data-password"),save=el("data-export"),preview=el("data-preview"),
    apply=el("data-import"),file=el("data-file"),verify=el("data-saved"),message=el("data-message"),meter=el("data-progress");
  let port,app,receipt,proposal,pending,busy=false;
  function state(){
    panel.hidden=!port;
    el("data-controls").disabled=busy;
    apply.hidden=!proposal;
    apply.disabled=!proposal || !receipt;
    verify.hidden=!pending;
    onReceipt(!!receipt);
  }
  function clear(){
    port=app=receipt=proposal=pending=null;pass.value=el("data-repeat").value=file.value=el("data-verify-file").value="";
    message.textContent="";meter.hidden=true;el("data-plan").textContent="";state();
  }
  function attach(selected,identity){
    clear();port=selected;app=identity;state();
  }
  function progress(text,fraction){
    message.textContent=text+" · "+Math.round(fraction*100)+"%";
    meter.hidden=false;meter.value=fraction;
  }
  async function operation(action){
    if(busy || !port)return;
    busy=true;state();lock(true);
    try{await action();}catch(error){message.textContent=error.name==="AbortError"?"Cancelled.":error.message;}
    finally{busy=false;meter.hidden=true;lock(false);state();}
  }
  async function matches(saved,expected){
    return saved.size===expected.size && await digest(await saved.arrayBuffer())===expected.hash;
  }
  function verified(archive){
    receipt=archive;pending=null;
    message.textContent="Export saved and verified. Keep the file and its password.";
  }
  save.onclick=()=>operation(async()=>{
    const password=pass.value;
    if(password.length<8)throw Error("Enter an export password of at least eight characters.");
    if(password!==el("data-repeat").value)throw Error("The export passwords differ. Enter them again.");
    const name="Companion-"+app.version+"-"+new Date().toISOString().replace(/[:.]/g,"-")+".dialdata";
    let handle;
    if(typeof window.showSaveFilePicker==="function"){
      try{handle=await window.showSaveFilePicker({suggestedName:name,types:[{description:"Questwheel player data",accept:{"application/octet-stream":[".dialdata"]}}]});}
      catch(error){if(!["SecurityError","NotAllowedError"].includes(error.name))throw error;}
      if(handle && (await handle.getFile()).size)throw Error("Choose a new file to keep the previous backup.");
    }
    receipt=pending=null;
    message.textContent="Reading player data. Keep the dial connected.";
    const archive=await withRom(port,loader=>snapshot(loader,app,progress));
    const blob=await seal(archive,password);
    const expected={archive,size:blob.size,hash:await digest(await blob.arrayBuffer())};
    if(handle){
      if((await handle.getFile()).size)throw Error("The chosen file changed. Export to a new file.");
      const writer=await handle.createWritable();
      try{await writer.write(blob);await writer.close();}catch(error){await writer.abort().catch(()=>{});throw error;}
      if(!await matches(await handle.getFile(),expected))throw Error("The saved copy did not verify. Export again.");
      verified(archive);
    }else{
      const link=document.createElement("a"),url=URL.createObjectURL(blob);
      link.href=url;link.download=name;link.click();setTimeout(()=>URL.revokeObjectURL(url),60000);
      pending=expected;message.textContent="Choose the downloaded copy below to verify it.";
    }
  });
  el("data-verify-file").onchange=()=>operation(async()=>{
    const copy=el("data-verify-file").files[0];
    if(!pending || !copy)return;
    if(!await matches(copy,pending))throw Error("Choose the exact file you just downloaded.");
    verified(pending.archive);
  });
  function clearPreview(){proposal=null;el("data-plan").textContent="";state();}
  file.onchange=pass.oninput=clearPreview;
  preview.onclick=()=>operation(async()=>{
    clearPreview();
    const selected=file.files[0];if(!selected || selected.size>maxArchive)throw Error("Choose a Questwheel .dialdata export.");
    const archive=await unseal(selected,pass.value);
    const kind=migration(archive.meta,app);
    await withRom(port,loader=>identify(loader,{...app,mac:archive.meta.mac}));
    const when=new Date(archive.meta.created).toLocaleString();
    el("data-plan").textContent=kind+" the "+when+" export from "+archive.meta.version+" to "+app.version+
      " on dial "+archive.meta.mac.slice(-8)+". This replaces all characters, artwork, play state and settings with that copy.";
    proposal=archive;
    message.textContent=receipt?"Review the replacement, then confirm.":"Save a verified export of this dial before confirming.";
    apply.textContent=kind==="Migrate"?"Confirm migration":"Confirm replacement";
  });
  apply.onclick=()=>operation(async()=>{
    if(!receipt || !proposal)throw Error("Preview the file and export the current dial first.");
    const chosen=proposal;
    message.textContent="Checking the dial and current backup…";
    try{
      await withRom(port,loader=>restore(loader,chosen,app,receipt,progress));
    }catch(error){
      receipt=null;
      throw Error(error.message+" Keep both export files. Reconnect, save the current state to a new file and retry the original import.");
    }
    receipt=proposal=null;el("data-plan").textContent="";
    message.textContent="Data verified. Checking the restarted Questwheel…";
    for(let attempt=0;attempt<15;attempt++){
      await pause(1000);
      const running=await readCompanion(port,1100).catch(()=>null);
      if(running?.buildId!==app.buildId || running.validity!==2)continue;
      await pause(1800);
      const setup=await openSetup(port).catch(()=>null);
      if(!setup)continue;
      try{
        const status=await setup.request("status");
        if(!Array.isArray(status.library))continue;
        message.textContent="Import verified. Questwheel "+running.version+" restarted with "+status.library.length+" saved character(s).";
        pass.value=el("data-repeat").value=file.value="";return;
      }finally{await setup.close();}
    }
    throw Error("Data verified on flash. Reconnect and check the roster in USB setup to confirm restart.");
  });
  return {attach,clear,get checkpoint(){return receipt?.meta;},get busy(){return busy;},get saved(){return !!receipt;}};
}
