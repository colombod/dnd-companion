#include "setup_wifi.h"
#include "puck_host.h"
#include <WiFi.h>
#include <WebServer.h>
#include "networks.h"
#include <esp_random.h>
#include "phone_page.h"
#include "photo_portal.h"
#include "usb_art.h"

static WebServer server(80);
static uint32_t lastSetupRequest;
String accessName, accessPassword;
bool setupActive;

uint32_t characterLinkId(const String &input) {
    String url = input;
    url.trim();
    const char *prefix = "https://www.dndbeyond.com/characters/";
    const char *other = "https://dndbeyond.com/characters/";
    if (url.startsWith(prefix)) url.remove(0, strlen(prefix));
    else if (url.startsWith(other)) url.remove(0, strlen(other));
    else return 0;
    uint64_t id = 0;
    size_t i = 0;
    while (i < url.length() && url[i] >= '0' && url[i] <= '9') {
        id = id * 10 + (url[i++] - '0');
        if (id > UINT32_MAX) return 0;
    }
    if (!i || (i < url.length() && url[i] != '/' && url[i] != '?' && url[i] != '#')) return 0;
    return id;
}
static bool fromSetupNetwork() {
    if (setupActive && server.client().localIP() == WiFi.softAPIP()) {
        lastSetupRequest = millis();
        return true;
    }
    server.send(403, "text/plain", ui::tr("Join the dial setup network."));
    return false;
}
static uint32_t postedId() {
    String s=server.arg("id");
    if (!s.length() || s.length()>10) return 0;
    uint64_t n=0;
    for (size_t i=0;i<s.length();++i) {
        if (s[i]<'0' || s[i]>'9') return 0;
        n=n*10+(s[i]-'0');
    }
    return n<=UINT32_MAX ? n : 0;
}
void wifiBegin() {
    networksBegin();
    photoRoutes(server);
    server.on("/", HTTP_GET, [] {
        if (!fromSetupNetwork()) return;
        // Only an intentional request to the local address opens the phone UI.
        const String address=WiFi.softAPIP().toString();
        if (server.hostHeader()!=address && server.hostHeader()!=address+":80") {
            server.send(404,"text/plain","Not found");
            return;
        }
        server.sendHeader("Cache-Control","no-store");
        server.send_P(200, "text/html; charset=utf-8", phonePage());
    });
    server.on("/setup.css", HTTP_GET, [] {
        if (!fromSetupNetwork()) return;
        server.sendHeader("Cache-Control","no-cache");
        server.send_P(200, "text/css; charset=utf-8", phone_css);
    });
    server.on("/status", HTTP_GET, [] {
        if (!fromSetupNetwork()) return;
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", libraryStatus());
    });
    server.onNotFound([] {
        if (!fromSetupNetwork()) return;
        server.send(404, "text/plain", "Not found");
    });
    server.on("/wifi", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const char *error = connectNetwork(server.arg("ssid"),server.arg("pass"),server.arg("reuse")=="1");
        server.send(error?400:202,"text/plain",ui::tr(error?error:"Connecting to the selected network."));
    });
    server.on("/wifi/save", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const char *error=saveNetwork(server.arg("ssid"),server.arg("pass"),server.arg("reuse")=="1");
        server.send(error?400:200,"text/plain",ui::tr(error?error:"Network saved"));
    });
    server.on("/wifi/scan", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        scanNetworks(); server.send(202,"text/plain",ui::tr("Scanning nearby networks."));
    });
    server.on("/wifi/forget", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const char *error=forgetNetwork(server.arg("ssid"));
        server.send(error?400:200,"text/plain",ui::tr(error?error:"Network forgotten."));
    });
    server.on("/language",HTTP_POST,[] {
        if (!fromSetupNetwork()) return;
        bool ok=setDisplayLanguage(server.arg("language"));
        server.send(ok?200:400,"text/plain",ok?"OK":ui::tr("Could not save language."));
    });
    server.on("/picker/art",HTTP_POST,[] {
        if (!fromSetupNetwork()) return;
        bool ok=setPickerArt(server.arg("mode"));
        server.send(ok?200:400,"text/plain",ui::tr(ok?"Picker appearance saved.":"Could not save picker appearance."));
    });
    server.on("/local/validate", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const String &body=server.arg("plain");
        JsonDocument input;
        const char *error="Invalid character file";
        if (body.length()<=4000 && !deserializeJson(input,body)) error=validateLocalFile(input.as<JsonObjectConst>());
        server.send(error?400:200,"text/plain",error?error:"OK");
    });
    server.on("/local/file", HTTP_GET, [] {
        if (!fromSetupNetwork()) return;
        JsonDocument reply;
        const char *error=localFile(postedId(),reply);
        String body;
        if (!error) serializeJson(reply,body);
        server.sendHeader("Cache-Control","no-store");
        server.send(error?404:200,error?"text/plain":"application/json",error?String(error):body);
    });
    server.on("/local/file", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const String &body=server.arg("plain");
        JsonDocument input,reply;
        if (body.length()>4000 || deserializeJson(input,body) || !input["id"].is<uint32_t>() ||
            !input["revision"].is<uint32_t>()) {server.send(400,"text/plain","Invalid character request"); return;}
        const char *error=saveLocalFile(input["id"],input["revision"],input["file"].as<JsonObjectConst>(),reply);
        String result;
        if (!error) serializeJson(reply,result);
        server.send(error?409:200,error?"text/plain":"application/json",error?String(error):result);
    });
    server.on("/character/edit", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const char *error=editLink(postedId(),characterLinkId(server.arg("link")));
        server.send(error?400:202,"text/plain",ui::tr(error?error:"Checking the replacement link."));
    });
    server.on("/character/remove", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const char *error=removeLink(postedId());
        server.send(error?400:200,"text/plain",ui::tr(error?error:"Character removed."));
    });
    server.on("/review", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        if (server.arg("apply")!="0" && server.arg("apply")!="1") { server.send(400,"text/plain",ui::tr("Choose Apply or Keep current.")); return; }
        const char *error=decideReview(postedId(),server.arg("apply")=="1");
        server.send(error?409:200,"text/plain",ui::tr(error?error:"Decision saved."));
    });
    server.on("/character", HTTP_POST, [] {
        if (!fromSetupNetwork()) return;
        const char *error = queueLinks(server.arg("link"));
        server.send(error ? 400 : 202, "text/plain", ui::tr(error ? error : "Links queued on the dial."));
    });
}
bool setupOpen() {
    if(puckHost::active())return false;
    if (setupActive) return true;
    if (!networkEnabled()) return false;
    char secret[13];
    snprintf(secret, sizeof(secret), "%08lX%04lX", (unsigned long)esp_random(), (unsigned long)(esp_random() & 0xffff));
    accessPassword = secret;
    accessName = "Companion-" + String((uint16_t)(ESP.getEfuseMac() >> 32), HEX);
    WiFi.mode(WIFI_AP_STA);
    setupActive = WiFi.softAP(accessName.c_str(), secret);
    if (setupActive) { server.begin(); lastSetupRequest = millis(); scanNetworks(); }
    return setupActive;
}
void setupClose() {
    if (!setupActive) return;
    server.stop();
    WiFi.softAPdisconnect(true);
    accessPassword = "";
    setupActive = false;
}
void setupPoll() {
    if(!puckHost::transportActive() || puckHost::venueEnabled())networksPoll(setupActive);
    photoPoll();
    usbArtPoll();
    if (!setupActive) return;
    server.handleClient();
    if (millis() - lastSetupRequest >= 600000) setupClose();
}
