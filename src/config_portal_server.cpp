#include "config_portal_server.h"

#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include "config_portal.h"
#include "settings.h"
#include "ble_keyboard.h"
#include "ble_bonds.h"

static WebServer server(80);

static const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1"><title>2FA Gadget Setup</title><style>
body{max-width:900px;margin:24px auto;padding:0 16px;font:15px ui-monospace,monospace;color:#17212b;background:#edf3f3}h1{font:700 28px Georgia,serif}fieldset{margin:18px 0;padding:14px;border:1px solid #94a8a4;background:#fff}legend{font-weight:bold}input,select,button{box-sizing:border-box;padding:8px;margin:3px;max-width:100%}input{min-width:110px}button{border:1px solid #385b5b;background:#e0ecea;cursor:pointer}.row{display:flex;gap:5px;align-items:center;flex-wrap:wrap}.device-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}.device-grid label{display:flex;flex-direction:column;gap:4px}.device-grid label.toggle{grid-column:1/-1;display:block}.wide{min-width:260px}.danger{background:#f4dddd}.notice{position:sticky;bottom:10px;background:#17212b;color:#fff;padding:10px;display:none}@media(max-width:600px){body{margin:12px auto}.device-grid{grid-template-columns:1fr}.wide{min-width:180px}}
</style></head><body><h1>2FA Gadget Setup</h1><p>Changes are stored immediately after Save. Restart normally to use the gadget.</p><form id="form"><fieldset><legend>Device</legend><div class="device-grid"><label>Lock PIN <input id="lockPin" maxlength="16"></label><label>Brightness <input id="brightness" type="number" min="0" max="100">%</label><label>Display orientation <select id="flip180"><option value="0">Landscape</option><option value="1">Landscape, rotated 180&deg;</option></select></label><label class="toggle"><input id="serialDebug" type="checkbox"> Enable serial debug</label><label class="toggle"><input id="sendEnterAfterOtp" type="checkbox"> Send Enter key after typing an OTP or PIN</label></div></fieldset><fieldset><legend>Time</legend><div class="row"><label>POSIX timezone <input id="timezone" class="wide"></label><label>NTP server 1 <input id="ntp0"></label><label>NTP server 2 <input id="ntp1"></label><label>NTP server 3 <input id="ntp2"></label></div></fieldset><fieldset><legend>Wi-Fi networks</legend><div id="wifi"></div><button type="button" onclick="addWifi()">Add network</button></fieldset><fieldset><legend>OTP entries</legend><div id="otps"></div><button type="button" onclick="addOtp()">Add OTP</button></fieldset><fieldset><legend>Static PIN entries</legend><div id="pins"></div><button type="button" onclick="addPin()">Add static PIN</button></fieldset><button>Save settings</button></form><fieldset><legend>Backup and restore</legend><button onclick="downloadBackup()">Download backup</button><input id="restore" type="file" accept="application/json"><button onclick="restoreBackup()">Restore backup</button></fieldset><div id="notice" class="notice"></div><script>
let config={};const $=id=>document.getElementById(id);const safe=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));function note(s){$('notice').textContent=s;$('notice').style.display='block'}function row(html){return '<div class="row">'+html+' <button type="button" class="danger" onclick="this.parentNode.remove()">Remove</button></div>'}function input(cls,v,ph,type='text'){return '<input class="'+cls+'" type="'+type+'" placeholder="'+ph+'" value="'+safe(v)+'">'}
function addWifi(v={}){$('wifi').insertAdjacentHTML('beforeend',row(input('ssid',v.ssid,'SSID')+input('password',v.password,'Password','password')))}function addOtp(v={}){$('otps').insertAdjacentHTML('beforeend',row(input('otpName',v.name,'Name')+input('otpSecret',v.secret,'Base32 secret')+input('digits',v.digits??6,'Digits','number')+input('period',v.period??30,'Period seconds','number')+'<select class="algorithm"><option value="0">Auto</option><option value="1">SHA1</option><option value="2">SHA256</option><option value="3">SHA512</option></select>'));$('otps').lastElementChild.querySelector('.algorithm').value=v.algorithm??0}function addPin(v={}){$('pins').insertAdjacentHTML('beforeend',row(input('pinName',v.name,'Name')+input('pinValue',v.value,'PIN')+'<label>Show preview <input class="showInPreview" type="checkbox" '+(v.showInPreview!==false?'checked':'')+'></label>'))}function vals(cls){return [...document.querySelectorAll('#'+cls+' .row')]}
function collect(){return {version:1,lockPin:$('lockPin').value,brightness:+$('brightness').value,flip180:$('flip180').value==='1',serialDebug:$('serialDebug').checked,sendEnterAfterOtp:$('sendEnterAfterOtp').checked,timezone:$('timezone').value,ntpServers:[$('ntp0').value,$('ntp1').value,$('ntp2').value],wifi:vals('wifi').map(r=>({ssid:r.querySelector('.ssid').value,password:r.querySelector('.password').value})),otps:vals('otps').map(r=>({name:r.querySelector('.otpName').value,secret:r.querySelector('.otpSecret').value,digits:+r.querySelector('.digits').value,period:+r.querySelector('.period').value,algorithm:+r.querySelector('.algorithm').value})),staticPins:vals('pins').map(r=>({name:r.querySelector('.pinName').value,value:r.querySelector('.pinValue').value,showInPreview:r.querySelector('.showInPreview').checked}))}}
function render(c){config=c;$('lockPin').value=c.lockPin||'';$('brightness').value=c.brightness;$('flip180').value=c.flip180?'1':'0';$('serialDebug').checked=c.serialDebug;$('sendEnterAfterOtp').checked=c.sendEnterAfterOtp;$('timezone').value=c.timezone||'UTC0';$('ntp0').value=c.ntpServers?.[0]||'';$('ntp1').value=c.ntpServers?.[1]||'';$('ntp2').value=c.ntpServers?.[2]||'';$('wifi').innerHTML='';$('otps').innerHTML='';$('pins').innerHTML='';c.wifi.forEach(addWifi);c.otps.forEach(addOtp);c.staticPins.forEach(addPin)}async function api(url,data){let r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});if(!r.ok)throw Error(await r.text());return r.json()}$('form').onsubmit=async e=>{e.preventDefault();try{render(await api('/api/config',collect()));note('Saved. Restart normally to apply rotation and serial changes.')}catch(e){note(e.message)}};function downloadBackup(){let b=new Blob([JSON.stringify(collect(),null,2)],{type:'application/json'}),a=document.createElement('a');a.href=URL.createObjectURL(b);a.download='2fa-gadget-backup.json';a.click();URL.revokeObjectURL(a.href)}async function restoreBackup(){let f=$('restore').files[0];if(!f)return note('Choose a backup file first');try{render(await api('/api/config',JSON.parse(await f.text())));note('Backup restored. Restart normally to apply rotation and serial changes.')}catch(e){note(e.message)}}fetch('/api/config').then(r=>r.json()).then(render).catch(e=>note(e.message));
$('notice').insertAdjacentHTML('beforebegin','<fieldset><legend>Paired Bluetooth devices</legend><p>Default marks a preferred host; other paired hosts can still connect. Pair new devices in normal gadget mode. Changes here are saved immediately.</p><div id="bluetoothDevices">Loading pairings...</div><button id="refreshBluetooth" type="button">Refresh</button><button id="clearBluetoothDefault" type="button">Clear default</button></fieldset>');
function renderBluetooth(data){const list=$('bluetoothDevices');list.textContent='';$('clearBluetoothDefault').disabled=!data.enabled||!data.devices.some(d=>d.isDefault);if(!data.enabled){list.textContent='Bluetooth is disabled in this firmware.';return}if(!data.devices.length){list.textContent='No paired devices.';return}for(const device of data.devices){const row=document.createElement('div');row.className='row';const label=document.createElement('span');label.textContent=(device.name||'Unknown')+' ('+device.address+')'+(device.isDefault?' - Default':'');row.appendChild(label);for(const action of ['default','delete']){const button=document.createElement('button');button.type='button';button.textContent=action==='default'?'Set default':'Delete';button.className=action==='delete'?'danger':'';button.disabled=action==='default'&&device.isDefault;button.onclick=()=>changeBluetooth(action,device.address,button);row.appendChild(button)}list.appendChild(row)}}
async function loadBluetooth(){const response=await fetch('/api/bluetooth');if(!response.ok)throw Error(await response.text());renderBluetooth(await response.json())}
async function changeBluetooth(action,address,button){if(action==='delete'&&!confirm('Delete this pairing? Forget 2FA Gadget on the host before pairing again.'))return;button.disabled=true;try{const data=await api('/api/bluetooth/'+action,{address});button.disabled=false;renderBluetooth(data);note(action==='delete'?'Pairing deleted. Forget 2FA Gadget on that host before pairing again.':address?'Preferred device saved. Other paired hosts can still connect.':'Default cleared.')}catch(error){button.disabled=false;note(error.message)}}
$('refreshBluetooth').onclick=()=>loadBluetooth().catch(error=>note(error.message));$('clearBluetoothDefault').onclick=()=>changeBluetooth('default','',$('clearBluetoothDefault'));loadBluetooth().catch(error=>{ $('bluetoothDevices').textContent='Could not load pairings.';note(error.message)});
</script></body></html>
)HTML";

static void sendSettings() { server.send(200, "application/json", settings().exportJson()); }
static void saveSettings() {
    String error;
    if (!settings().importJson(server.arg("plain"), error)) { server.send(400, "text/plain", error); return; }
    if (!settings().save()) { server.send(500, "text/plain", "Could not save settings"); return; }
    sendSettings();
}

static void sendBluetooth() {
    JsonDocument document;
    document["enabled"] = ENABLE_BLUETOOTH != 0;
    JsonArray devices = document["devices"].to<JsonArray>();
#if ENABLE_BLUETOOTH
    std::vector<BleBond> bonds;
    String error;
    if (!bleBondsList(bonds, error)) {
        server.send(500, "text/plain", error);
        return;
    }
    for (const auto &bond : bonds) {
        JsonObject device = devices.add<JsonObject>();
        device["address"] = bond.address;
        device["name"] = bond.name;
        device["isDefault"] = bond.isDefault;
    }
#else
    (void)devices;
#endif
    String output;
    serializeJson(document, output);
    server.send(200, "application/json", output);
}

static void changeBluetooth(bool remove) {
    if (!ENABLE_BLUETOOTH) {
        server.send(403, "text/plain", "Bluetooth is disabled in this firmware");
        return;
    }
    JsonDocument document;
    if (deserializeJson(document, server.arg("plain")) ||
        !document["address"].is<String>()) {
        server.send(400, "text/plain", "A Bluetooth address string is required");
        return;
    }
    String address = document["address"].as<String>();
    String error;
    bool changed = remove ? bleBondsDelete(address, error)
                          : bleBondsSetDefault(address, error);
    if (!changed) {
        server.send(409, "text/plain", error);
        return;
    }
    sendBluetooth();
}

void ConfigPortalServer::begin() {
    bleKeyboardBegin(false);
    WiFi.mode(WIFI_AP);
    IPAddress ip, gateway, subnet;
    ip.fromString(CONFIG_AP_IP); gateway.fromString(CONFIG_AP_GATEWAY); subnet.fromString(CONFIG_AP_SUBNET);
    WiFi.softAPConfig(ip, gateway, subnet);
    WiFi.softAP(CONFIG_AP_SSID, CONFIG_AP_PASSWORD);
    MDNS.begin("2fagadget");
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", PAGE); });
    server.on("/api/config", HTTP_GET, sendSettings);
    server.on("/api/config", HTTP_POST, saveSettings);
    server.on("/api/bluetooth", HTTP_GET, sendBluetooth);
    server.on("/api/bluetooth/default", HTTP_POST, [] { changeBluetooth(false); });
    server.on("/api/bluetooth/delete", HTTP_POST, [] { changeBluetooth(true); });
    server.onNotFound([] { server.sendHeader("Location", "/"); server.send(302); });
    server.begin();
}

void ConfigPortalServer::loop() { server.handleClient(); }
