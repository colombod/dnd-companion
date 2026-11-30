#include "usb_setup.h"
#include "usb_art.h"
#include "board.h"
#include "setup_wifi.h"
#include "networks.h"
#include "ota.h"
#include "ui_language.h"

void usbSetupRequest(const char *payload) {
    JsonDocument request;
    if (deserializeJson(request,payload) || !request["seq"].is<uint32_t>()) return;
    const uint32_t seq=request["seq"];
    const String op=request["op"] | "";
    JsonDocument reply;
    reply.to<JsonObject>();
    const char *error=nullptr;
    if (op=="hello") {
        reply["board"]="waveshare-esp32-s3-knob-touch-lcd-1.8";
        usbArtDiscard();
        reply["protocol"]=1;
        reply["artwork"]=1;
        reply["portraitEditing"]=true;
        reply["dial"]=dialCode();
        reply["version"]=ota::version();
        reply["build"]=ota::buildId();
    } else if (op=="status") {
        Serial.printf("DIALCFG %lu %s\n",(unsigned long)seq,libraryStatus().c_str());
        return;
    } else if (ota::busy()) error="Firmware update in progress";
    else if (op=="local.validate") error=validateLocalFile(request["file"].as<JsonObjectConst>());
    else if (op=="local.read") error=localFile(request["id"] | 0u, reply);
    else if (op=="local.save" && request["id"].is<uint32_t>() && request["revision"].is<uint32_t>())
        error=saveLocalFile(request["id"], request["revision"], request["file"].as<JsonObjectConst>(), reply);
    else if (op.startsWith("art.")) error=usbArtRequest(op,request,reply);
    else if (op=="scan") {
        if (!networkEnabled()) error="Wi-Fi off";
        else scanNetworks();
    } else if (op=="save" || op=="connect") {
        const String ssid=request["ssid"] | "";
        const String pass=request["pass"] | "";
        const bool reuse=request["reuse"] | false;
        error=op=="save"?saveNetwork(ssid,pass,reuse):connectNetwork(ssid,pass,reuse);
    } else if (op=="forget") error=forgetNetwork(request["ssid"] | "");
    else if (op=="add") error=queueLinks(request["link"] | "");
    else if (op=="edit") error=editLink(request["id"] | 0u,characterLinkId(request["link"] | ""));
    else if (op=="remove") error=removeLink(request["id"] | 0u);
    else if (op=="review" && request["apply"].is<bool>()) error=decideReview(request["id"] | 0u,request["apply"]);
    else if (op=="language") {
        if (!setDisplayLanguage(request["language"] | "")) error="Could not save language.";
    } else if (op=="picker") {
        if (!setPickerArt(request["mode"] | "")) error="Could not save picker appearance.";
    } else error="Unknown setup command";
    if (error) reply["error"]=ui::tr(error);
    String data;
    serializeJson(reply,data);
    Serial.printf("DIALCFG %lu %s\n",(unsigned long)seq,data.c_str());
}
