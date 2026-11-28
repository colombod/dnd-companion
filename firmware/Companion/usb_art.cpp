#include <Arduino.h>
#include <mbedtls/base64.h>
#include "usb_art.h"
#include "photo_portal.h"
#include "portraits.h"
#include "face.h"

namespace {
struct Upload {
    uint8_t *data;
    uint32_t token, id, source, lastUse, checksum;
    size_t size, received;
    ArtLayer layer;
} upload{};
struct Download {
    uint8_t *data;
    size_t size;
    uint32_t token, id, lastUse;
    ArtLayer layer;
} download{};

void clearDownload() { free(download.data); download={}; }
bool addChunk(JsonDocument &reply,const uint8_t *data,size_t size) {
    unsigned char encoded[2049];
    size_t length=0;
    if (mbedtls_base64_encode(encoded,sizeof(encoded),&length,data,size)!=0) return false;
    reply["data"]=String(reinterpret_cast<char *>(encoded),length);
    return true;
}
const char *readChunk(const JsonDocument &request,JsonDocument &reply,uint32_t id) {
    ArtLayer layer;
    const auto *sheet=getSheet(id);
    if (!sheet || !parseArtLayer(request["kind"] | "",layer) ||
        (layer==ArtLayer::Icon && !iconCurrent(id,iconSource(sheet->avatar))))
        return "Saved artwork unavailable.";
    const size_t offset=request["offset"] | 0u;
    if (!request["offset"].is<uint32_t>()) return "Invalid image offset.";
    if (!offset) {
        clearDownload();
        download.data=readSavedArtwork(id,layer,download.size);
        if (!download.data) return "Saved artwork unavailable.";
        download.id=id; download.layer=layer; download.token=esp_random()|1u;
    }
    else if (!download.data || download.id!=id || download.layer!=layer || download.token!=(request["token"] | 0u))
        return "Artwork transfer expired.";
    if (offset>=download.size) return "Invalid image offset.";
    download.lastUse=millis();
    const size_t count=std::min(size_t(1536),download.size-offset);
    reply["size"]=download.size; reply["token"]=download.token; reply["offset"]=offset;
    if (!addChunk(reply,download.data+offset,count)) return "Icon transfer interrupted";
    if (offset+count==download.size) clearDownload();
    return nullptr;
}
}

void usbArtDiscard() {
    clearDownload();
    free(upload.data);
    upload={};
}
void usbArtPoll() {
    if (upload.data && millis()-upload.lastUse>20000) {free(upload.data);upload={};}
    if (download.data && millis()-download.lastUse>20000) clearDownload();
}

const char *usbArtRequest(const String &op, const JsonDocument &request, JsonDocument &reply) {
    const uint32_t id=request["id"] | 0u;
    const uint32_t source=request["source"] | 0u;
    if (op=="art.saved") return readChunk(request,reply,id);
    if (op=="art.restorePortrait") return restoreLinkedPortrait(id);
    if (op=="art.reset") return resetCharacterBackground(id);
    if (op=="art.source") {
        if (!source) return "Missing profile icon source.";
        const IconPreview view=profileIconPreview(id,source);
        if (view.status==202) {reply["pending"]=true;return nullptr;}
        if (view.status!=200) return view.message;
        reply["size"]=view.size;
        if (!request["offset"].isNull()) {
            if (!request["offset"].is<uint32_t>()) return "Invalid image offset.";
            const size_t at=request["offset"].as<uint32_t>();
            if (at>=view.size) return "Invalid image offset.";
            const size_t n=std::min(size_t(1536),view.size-at);
            if (!addChunk(reply,view.data+at,n)) return "Icon transfer interrupted";
        }
        return nullptr;
    }
    if (op=="art.begin") {
        const String kind=request["kind"] | "";
        ArtLayer layer;
        if (!parseArtLayer(kind,layer)) return "Check image dimensions, size and selected character.";
        const auto *sheet=getSheet(id);
        const size_t size=request["size"] | 0u;
        if (!sheet || !size || size>(layer==ArtLayer::Background?backgroundLimit:iconLimit) ||
            (layer==ArtLayer::Icon && (!source || source!=iconSource(sheet->avatar))) || !request["hash"].is<uint32_t>())
            return "Check image dimensions, size and selected character.";
        usbArtDiscard();
        auto *data=static_cast<uint8_t *>(ps_malloc(size));
        if (!data) return "Try again when the dial is idle";
        upload={data,esp_random()|1u,id,source,millis(),request["hash"].as<uint32_t>(),size,0,layer};
        reply["token"]=upload.token;
        return nullptr;
    }
    if (!upload.data || (request["token"] | 0u)!=upload.token) return "Artwork transfer expired.";
    upload.lastUse=millis();
    if (op=="art.cancel") {usbArtDiscard();return nullptr;}
    if (op=="art.part") {
        const char *part=request["data"] | "";
        const size_t length=strlen(part);
        if (!request["offset"].is<uint32_t>() || request["offset"].as<uint32_t>()!=upload.received ||
            !length || length>160 || length%4) return "Invalid artwork chunk.";
        uint8_t decoded[120];
        size_t count=0;
        if (mbedtls_base64_decode(decoded,sizeof(decoded),&count,reinterpret_cast<const uint8_t *>(part),length)!=0 ||
            !count || count>upload.size-upload.received) return "Invalid artwork chunk.";
        memcpy(upload.data+upload.received,decoded,count);
        upload.received+=count;
        reply["received"]=upload.received;
        return nullptr;
    }
    if (op!="art.finish") return "Unknown setup command";
    const auto *sheet=getSheet(upload.id);
    uint32_t hash=2166136261u;
    for (size_t i=0;i<upload.received;++i) hash=(hash^upload.data[i])*16777619u;
    const bool ok=sheet && upload.size==upload.received && hash==upload.checksum &&
        (upload.layer!=ArtLayer::Icon || iconSource(sheet->avatar)==upload.source) &&
        saveArtwork(upload.id,upload.layer,upload.data,upload.size,upload.source);
    usbArtDiscard();
    if (!ok) return "Check image dimensions, size and selected character.";
    artworkChanged();
    return nullptr;
}
