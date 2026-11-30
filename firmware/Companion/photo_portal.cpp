#include "ui_language.h"
#include "photo_portal.h"
#include "portraits.h"
#include "face.h"
#include "body.h"
#include "setup_wifi.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>

namespace {
WebServer *web;
bool onAP() {return setupActive && web->client().localIP()==WiFi.softAPIP();}
uint8_t *upload;
size_t used;
uint32_t uploadId, uploadSource;
ArtLayer uploadLayer;
size_t uploadLimit;
bool uploadOk;
struct Preview {uint8_t *data; size_t size; uint32_t id, source;};
Preview cached{};
struct Request {String url;uint32_t id, source;};
QueueHandle_t results;
bool busy;
uint32_t usedAt;
bool trusted(const String &url) {
    return url.startsWith("https://www.dndbeyond.com/avatars/") || url.startsWith("https://media.dndbeyond.com/avatars/") ||
           url.startsWith("https://imgsrv.dndbeyond.com/avatars/") || url.startsWith("https://www.dndbeyond.com/content/");
}
void download(void *arg) {
    auto *q=static_cast<Request *>(arg);
    Preview result{nullptr,0,q->id,q->source};
    {
        NetworkClientSecure tls; tls.useBuiltinCACertBundle();tls.setHandshakeTimeout(8);
        HTTPClient http;http.setConnectTimeout(8000);http.setTimeout(8000);
        constexpr int limit=4*1024*1024;
        if (http.begin(tls,q->url) && http.GET()==200 && http.getSize()<=limit) {
            int n=http.getSize();
            Body body(n>0?n:limit);
            if (body.data && http.writeToStream(&body)>0 && !body.getWriteError() && (n<0 || body.length==size_t(n))) {
                result.data=body.data; result.size=body.length;body.data=nullptr;
            }
        }
    }
    delete q;xQueueSend(results,&result,portMAX_DELAY);vTaskDelete(nullptr);
}
void clearPreview() {free(cached.data);cached={};}
void source() {
    if (!onAP()) {web->send(403);return;}
    const uint32_t id=strtoul(web->arg("id").c_str(),nullptr,10);
    const uint32_t sourceId=strtoul(web->arg("source").c_str(),nullptr,10);
    const IconPreview view=profileIconPreview(id,sourceId);
    if (view.status!=200) {web->send(view.status,"text/plain",ui::tr(view.message));return;}
    if (!web->hasArg("offset")) {web->send(200,"text/plain",String(view.size));return;}
    const size_t offset=strtoul(web->arg("offset").c_str(),nullptr,10);
    if (offset>=view.size) {web->send(416);return;}
    web->send_P(200,"application/octet-stream",reinterpret_cast<const char *>(view.data+offset),
                std::min(size_t(12288),view.size-offset));
}
void receive() {
    if (!onAP() || !web->hasUpload()) return;
    auto &u=web->upload();
    if (u.status==UPLOAD_FILE_START) {
        free(upload);upload=nullptr;used=0;uploadOk=false;
        uploadId=strtoul(web->arg("id").c_str(),nullptr,10);
        String kind=web->arg("kind");
        if (!parseArtLayer(kind,uploadLayer)) return;
        uploadSource=strtoul(web->arg("source").c_str(),nullptr,10);
        auto *sheet=getSheet(uploadId);
        uploadLimit=uploadLayer==ArtLayer::Background?backgroundLimit:iconLimit;
        if (sheet && (uploadLayer!=ArtLayer::Icon || (uploadSource && uploadSource==iconSource(sheet->avatar))))
            upload=static_cast<uint8_t *>(ps_malloc(uploadLimit));
        uploadOk=upload!=nullptr;
    } else if (u.status==UPLOAD_FILE_WRITE && uploadOk) {
        if (u.currentSize>uploadLimit-used) uploadOk=false;
        else {memcpy(upload+used,u.buf,u.currentSize);used+=u.currentSize;}
    } else if (u.status==UPLOAD_FILE_ABORTED) {free(upload);upload=nullptr;uploadOk=false;}
}
}
IconPreview profileIconPreview(uint32_t id, uint32_t expectedSource) {
    const auto *sheet=getSheet(id);
    if (!beyondEnabled || !sheet || !trusted(sheet->avatar)) return {404,nullptr,0,"No supported avatar URL"};
    const uint32_t sourceId=iconSource(sheet->avatar);
    if (expectedSource && sourceId!=expectedSource) return {409,nullptr,0,"Profile icon changed. Refresh the sheet."};
    usedAt=millis();
    if (cached.id==id && cached.source==sourceId) {
        if (cached.data) return {200,cached.data,cached.size,nullptr};
        clearPreview(); // A manual retry can start a fresh request once the failure has been reported.
        return {422,nullptr,0,"Profile icon unavailable. Try again later."};
    }
    if (!busy) {
        if (!WiFi.isConnected()) return {409,nullptr,0,"Table Wi-Fi is offline"};
        clearPreview();
        if (!results) results=xQueueCreate(1,sizeof(Preview));
        auto *q=new(std::nothrow) Request{sheet->avatar,id,sourceId};
        busy=results && q && xTaskCreate(download,"avatar-https",10000,q,1,nullptr)==pdPASS;
        if (!busy) {delete q;return {503,nullptr,0,"Try again when the dial is idle"};}
    }
    return {202,nullptr,0,"Fetching avatar"};
}
const char *resetCharacterBackground(uint32_t id) {
    if (!getSheet(id)) return "Unknown character";
    if (!removeBackground(id)) return "Could not remove background.";
    artworkChanged();
    return nullptr;
}
const char *restoreLinkedPortrait(uint32_t id) {
    if (!getSheet(id)) return "Unknown character";
    if (!removeCustomPortrait(id)) return "Could not remove custom portrait.";
    artworkChanged();
    return nullptr;
}
void photoPoll() {
    Preview done{};
    if (busy && xQueueReceive(results,&done,0)==pdTRUE) {clearPreview();cached=done;busy=false;usedAt=millis();}
    if (cached.id && millis()-usedAt>90000) clearPreview();
}
void photoRoutes(WebServer &s) {
    web=&s;
    s.on("/avatar/source",HTTP_GET,source);
    s.on("/avatar",HTTP_POST,[] {
        if (!onAP()) {web->send(403);return;}
        const auto *sheet=getSheet(uploadId);
        bool ok=upload && uploadOk && sheet && (uploadLayer!=ArtLayer::Icon || uploadSource==iconSource(sheet->avatar)) &&
                saveArtwork(uploadId,uploadLayer,upload,used,uploadSource);
        free(upload);upload=nullptr;uploadOk=false;used=0;
        if (ok) artworkChanged();
        web->send(ok?200:422,"text/plain",ui::tr(ok?"Artwork saved":"Check image dimensions, size and selected character."));
    },receive);
    s.on("/avatar/saved",HTTP_GET,[] {
        if (!onAP()) {web->send(403);return;}
        const uint32_t id=strtoul(web->arg("id").c_str(),nullptr,10);
        ArtLayer layer;
        const auto *sheet=getSheet(id);
        if (!sheet || !parseArtLayer(web->arg("kind"),layer) ||
            (layer==ArtLayer::Icon && !iconCurrent(id,iconSource(sheet->avatar)))) {web->send(404);return;}
        size_t size=0;
        auto *image=readSavedArtwork(id,layer,size);
        if (!image) {web->send(404);return;}
        web->sendHeader("Cache-Control","no-store");
        web->send_P(200,"image/jpeg",reinterpret_cast<const char *>(image),size);
        free(image);
    });
    s.on("/avatar/restore-portrait",HTTP_POST,[] {
        if (!onAP()) {web->send(403);return;}
        const uint32_t id=strtoul(web->arg("id").c_str(),nullptr,10);
        const char *error=restoreLinkedPortrait(id);
        web->send(error?400:200,"text/plain",ui::tr(error?error:"Portrait reset to default."));
    });
    s.on("/avatar/reset",HTTP_POST,[] {
        if (!onAP()) {web->send(403);return;}
        uint32_t id=strtoul(web->arg("id").c_str(),nullptr,10);
        const char *error=resetCharacterBackground(id);
        web->send(error?400:200,"text/plain",ui::tr(error?error:"Background removed."));
    });
}
