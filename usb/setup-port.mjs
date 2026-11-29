// One outstanding request at a time. A timeout closes the session so that a
// late acknowledgement cannot be mistaken for the next player's operation.
export async function openSetup(port, onClose, timeout = 4000) {
  await port.open({ baudRate: 115200 });
  const reader = port.readable.getReader();
  const writer = port.writable.getWriter();
  const decoder = new TextDecoder();
  const encoder = new TextEncoder();
  let seq = 0, pending, closed = false, closing, chain = Promise.resolve();

  function close() {
    if (closing) return closing;
    closed = true;
    if (pending) pending.reject(new Error("USB disconnected. Reconnect and check the dial before retrying."));
    closing = (async () => {
      try { await reader.cancel(); } catch {}
      await reading;
      reader.releaseLock();
      writer.releaseLock();
      try { await port.close(); } finally { onClose?.(); }
    })();
    return closing;
  }
  const reading = (async () => {
    let partial = "";
    try {
      while (!closed) {
        const {done, value} = await reader.read();
        if (done) break;
        const lines = (partial + decoder.decode(value, {stream: true})).split("\n");
        partial = lines.pop();
        if (partial.length > 65536) break;
        for (const line of lines) {
          if (pending?.pulse && /^HAPTIC acknowledged=[01]\s*$/.test(line)) {
            pending.resolve({acknowledged:line.trim().endsWith("1")});
            continue;
          }
          const prefix = "DIALCFG " + pending?.seq + " ";
          if (!pending || !line.startsWith(prefix)) continue;
          try {
            const data = JSON.parse(line.slice(prefix.length));
            if (data.error) pending.reject(new Error(data.error));
            else pending.resolve(data);
          } catch (error) { pending.reject(error); }
        }
      }
    } finally { if (!closed) queueMicrotask(() => close().catch(() => {})); }
  })().catch(() => {});

  function request(op, fields = {}) {
    const run = async () => {
      if (closed) throw new Error("USB disconnected.");
      const id = ++seq;
      const pulse=op==="locate";
      const bytes = encoder.encode(pulse?"HAPTIC\n":"DIALCFG " + JSON.stringify({...fields, op, seq:id}) + "\n");
      if (bytes.length > 4097) throw new Error("Send fewer links at a time.");
      let timer;
      try {
        const reply = new Promise((resolve,reject) => {
          pending = {seq:id,pulse,resolve,reject};
          timer = setTimeout(() => {
            reject(new Error("No setup reply. Check the dial, firmware and USB plug orientation."));
            close().catch(() => {});
          }, timeout);
        });
        const [, data] = await Promise.all([writer.write(bytes), reply]);
        return data;
      } finally { clearTimeout(timer); pending = null; }
    };
    const result = chain.then(run);
    chain = result.catch(() => {});
    return result;
  }
  try {
    const identity = await request("hello");
    if (identity.board !== "waveshare-esp32-s3-knob-touch-lcd-1.8" || identity.protocol !== 1 || !/^[0-9A-F]{6}$/.test(identity.dial))
      throw new Error("The selected port did not identify a compatible Questwheel dial.");
    return {identity,request,close};
  } catch (error) { await close(); throw error; }
}

// Probe only previously granted Espressif ports, then release them before offering a choice.
export const dialFilter = {usbVendorId:0x303a, usbProductId:0x1001};
export async function findDials(ports, timeout = 1600) {
  const matching = ports.filter(port => {
    const info = port.getInfo();
    return info.usbVendorId === dialFilter.usbVendorId && info.usbProductId === dialFilter.usbProductId;
  });
  const results = await Promise.all(matching.map(async port => {
    try {
      const probe = await openSetup(port, undefined, timeout);
      const {identity} = probe;
      await probe.close();
      return {port, identity};
    } catch { return null; }
  }));
  return results.filter(Boolean);
}
