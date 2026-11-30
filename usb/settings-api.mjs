// Adapt the shared setup form's local routes to the selected USB session.
// No character links, artwork or credentials are sent to the guide host.
export function usbSettingsApi(session, translate = text => text) {
  let artTransfers = Promise.resolve();
  // Each dial has one snapshot and one staging buffer. Keep whole transfers in order.
  function transfer(run) {
    const next = artTransfers.then(run);
    artTransfers = next.catch(() => {});
    return next;
  }
  const ask = (op, fields) => session.request(op, fields);
  const text = (message, status = 200) => new Response(message, {status});
  const saved = message => text(translate(message));

  async function upload(id, kind, source, blob) {
    const limit = kind === "background" ? 40960 : ["icon","portrait"].includes(kind) ? 12288 : 0;
    if (!(blob instanceof Blob) || !blob.size || blob.size > limit) throw Error(translate("Image could not fit the dial."));
    const bytes = new Uint8Array(await blob.arrayBuffer());
    let hash = 2166136261;
    for (const value of bytes) hash = Math.imul(hash ^ value, 16777619) >>> 0;
    const {token} = await ask("art.begin", {id, kind, source, size:bytes.length, hash});
    if (!Number.isInteger(token) || token <= 0) throw Error(translate("Icon transfer interrupted"));
    try {
      for (let offset = 0; offset < bytes.length; offset += 120) {
        const part = bytes.subarray(offset, offset + 120);
        const data = btoa(String.fromCharCode(...part));
        const ack = await ask("art.part", {token, offset, data});
        if (ack.received !== offset + part.length) throw Error(translate("Icon transfer interrupted"));
      }
      await ask("art.finish", {token});
    } catch (error) {
      await ask("art.cancel", {token}).catch(() => {});
      throw error;
    }
    return saved("Artwork saved");
  }

  async function savedImage(id, kind) {
    const limit = kind === "background" ? 40960 : ["portrait","icon"].includes(kind) ? 12288 : 0;
    if (!limit) throw Error(translate("Saved artwork unavailable."));
    let offset = 0, token, size;
    const chunks = [];
    do {
      const reply = await ask("art.saved", {id, kind, offset, token});
      if (!Number.isInteger(reply.size) || reply.size < 1 || reply.size > limit ||
          !Number.isInteger(reply.token) || reply.token <= 0 || reply.offset !== offset ||
          (offset && (reply.token !== token || reply.size !== size))) throw Error(translate("Artwork transfer expired."));
      token = reply.token;
      size = reply.size;
      const data = Uint8Array.from(atob(reply.data), c => c.charCodeAt(0));
      if (!data.length || data.length > 1536 || offset + data.length > size) throw Error(translate("Artwork transfer expired."));
      chunks.push(data);
      offset += data.length;
    } while (offset < size);
    return new Response(new Blob(chunks, {type:"image/jpeg"}));
  }

  return async function request(path, options = {}) {
    const url = new URL(path, "https://dial.invalid");
    const params = url.searchParams;
    const body = options.body;
    try {
      if (url.pathname === "/local/validate" && options.method==="POST") {
        await ask("local.validate",{file:JSON.parse(body)});
        return text("OK");
      }
      if (url.pathname === "/local/file") {
        if (options.method === "POST") {
          const {id, revision, file} = JSON.parse(body);
          return Response.json(await ask("local.save", {id, revision, file}));
        }
        return Response.json(await ask("local.read", {id:Number(params.get("id"))}));
      }
      if (url.pathname === "/status") return Response.json(await ask("status"));
      if (url.pathname.startsWith("/avatar") && session.identity.artwork !== 1) {
        return text(translate("Update the dial firmware for USB artwork."), 409);
      }
      if ((url.pathname === "/avatar/saved" || url.pathname === "/avatar/restore-portrait" || params.get("kind") === "portrait") &&
          session.identity.portraitEditing !== true) return text(translate("Update the dial firmware to edit portraits."), 409);
      if (url.pathname === "/avatar/saved") return await transfer(() => savedImage(Number(params.get("id")), params.get("kind")));
      if (url.pathname === "/avatar/source") {
        const fields = {id:Number(params.get("id")), source:Number(params.get("source"))};
        if (params.has("offset")) fields.offset = Number(params.get("offset"));
        const reply = await ask("art.source", fields);
        if (reply.pending) return text("", 202);
        if (!Number.isSafeInteger(reply.size) || reply.size <= 0 || reply.size > 4194304) throw Error(translate("Profile icon unavailable."));
        if (!params.has("offset")) return text(String(reply.size));
        const data = Uint8Array.from(atob(reply.data), c => c.charCodeAt(0));
        if (!data.length || fields.offset + data.length > reply.size) throw Error(translate("Icon transfer interrupted"));
        return new Response(data);
      }
      if (options.method !== "POST") return text("", 405);
      if (url.pathname === "/avatar") return await transfer(() => upload(Number(params.get("id")), params.get("kind"), Number(params.get("source")), body.get("image")));
      const fields = Object.fromEntries(body || []);
      if ("id" in fields) fields.id = Number(fields.id);
      if ("reuse" in fields) fields.reuse = fields.reuse === "1";
      if ("apply" in fields) fields.apply = fields.apply === "1";
      const route = {
        "/wifi":["connect","Connecting to the selected network."],
        "/wifi/save":["save","Network saved"], "/wifi/forget":["forget","Network forgotten."],
        "/wifi/scan":["scan","Scanning nearby networks."], "/language":["language","OK"],
        "/picker/art":["picker","Picker appearance saved."], "/character":["add","Links queued on the dial."],
        "/character/edit":["edit","Checking the replacement link."], "/character/remove":["remove","Character removed."],
        "/avatar/restore-portrait":["art.restorePortrait","Portrait reset to default."],
        "/review":["review","Decision saved."], "/avatar/reset":["art.reset","Background removed."],
      }[url.pathname];
      if (!route) return text("", 404);
      await ask(route[0], fields);
      return saved(route[1]);
    } catch (error) {
      return text(error.message, 409);
    }
  };
}
