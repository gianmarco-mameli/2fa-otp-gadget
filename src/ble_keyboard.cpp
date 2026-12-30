#include "ble_keyboard.h"
#include "ble_keymap.h"
#include "battery.h"
#include "config.h"
#include "debug_log.h"
#include "ble_bonds.h"

#if ENABLE_BLUETOOTH
#include <atomic>
#include <BLEDevice.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>
#include <Preferences.h>

static std::atomic<bool> authenticated(false);
static std::atomic<bool> connected(false);
static std::atomic<bool> pairingAllowed(true);
static std::atomic<int32_t> passkey(-1);
static BLECharacteristic *inputReport = nullptr;
static BLEHIDDevice *hidDevice = nullptr;
static BLEServer *bleServer = nullptr;
static std::atomic<bool> advertisingEnabled(false);
static std::atomic<bool> runtimeEnabled(true);
static std::atomic<bool> blockPrevious(false);
static std::atomic<bool> notificationWritten(false);
static std::atomic<bool> reportAccepted(false);
static std::atomic<uint32_t> blockStarted(0);
static esp_bd_addr_t blockedAddress = {};
static esp_bd_addr_t blockedIdentity = {};
static bool blockedIdentityValid = false;
static portMUX_TYPE blockedMux = portMUX_INITIALIZER_UNLOCKED;
static Preferences bluetoothPrefs;
static bool preferencesAvailable = false;
static int lastBatteryLevel = -1;
static constexpr uint16_t NAME_CLIENT_APP_ID = 0x70;
static esp_gatt_if_t nameClientIf = ESP_GATT_IF_NONE;
static uint16_t nameConnection = UINT16_MAX;
static bool nameLookupRequested = false;
static esp_bd_addr_t peerAddress = {};
static esp_bd_addr_t bondedAddress = {};
static portMUX_TYPE addressMux = portMUX_INITIALIZER_UNLOCKED;
static char peerName[64] = {};
static portMUX_TYPE peerNameMux = portMUX_INITIALIZER_UNLOCKED;

static void saveNotificationSetting(bool enabled) {
    esp_bd_addr_t address;
    portENTER_CRITICAL(&addressMux);
    memcpy(address, bondedAddress, sizeof(address));
    portEXIT_CRITICAL(&addressMux);
    bleBondsSaveNotifications(address, enabled);
}

class KeyboardConfigCallbacks : public BLEDescriptorCallbacks {
    void onWrite(BLEDescriptor *descriptor) override {
        if (!connected.load() || !bleServer || bleServer->getConnectedCount() != 1)
            return;
        notificationWritten.store(true);
        if (authenticated.load()) {
            saveNotificationSetting(static_cast<BLE2902 *>(descriptor)->getNotifications());
        }
    }
};

static KeyboardConfigCallbacks keyboardConfigCallbacks;

class KeyboardReportCallbacks : public BLECharacteristicCallbacks {
    void onStatus(BLECharacteristic *, Status status, uint32_t) override {
        reportAccepted.store(status == Status::SUCCESS_NOTIFY);
    }
};

static KeyboardReportCallbacks keyboardReportCallbacks;

static bool isBlockedPeer(const uint8_t *address, bool identity) {
    bool result;
    portENTER_CRITICAL(&blockedMux);
    result = blockPrevious.load() &&
             uint32_t(millis() - blockStarted.load()) < 60000 &&
             (!identity || blockedIdentityValid) &&
             memcmp(address, identity ? blockedIdentity : blockedAddress, 6) == 0;
    portEXIT_CRITICAL(&blockedMux);
    return result;
}

static void keyboardGapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
    bleBondsGapEvent(event, param);
    if (event == ESP_GAP_BLE_ADV_START_COMPLETE_EVT &&
        param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS &&
        !advertisingEnabled.load() && esp_ble_gap_stop_advertising() != ESP_OK) {
        dbgPrint("[BLE] Could not stop advertising\n");
    }
}

static void clearPeerName() {
    portENTER_CRITICAL(&peerNameMux);
    peerName[0] = '\0';
    portEXIT_CRITICAL(&peerNameMux);
}

static void hostNameEvent(esp_gattc_cb_event_t event, esp_gatt_if_t clientIf,
                          esp_ble_gattc_cb_param_t *param) {
    if (event == ESP_GATTC_REG_EVT) {
        if (param->reg.app_id != NAME_CLIENT_APP_ID) return;
        if (param->reg.status == ESP_GATT_OK) nameClientIf = clientIf;
        else dbgPrint("[BLE] Host-name client registration failed\n");
        return;
    }
    if (clientIf != nameClientIf) return;
    if (event == ESP_GATTC_OPEN_EVT) {
        if (param->open.status != ESP_GATT_OK) {
            dbgPrint("[BLE] Host-name lookup unavailable: client open failed\n");
            return;
        }
        nameConnection = param->open.conn_id;
        portENTER_CRITICAL(&addressMux);
        bool matches = memcmp(param->open.remote_bda, peerAddress, sizeof(peerAddress)) == 0;
        portEXIT_CRITICAL(&addressMux);
        if (!authenticated.load() || !connected.load() ||
            !matches) {
            return;
        }
        // A virtual GATT client on the existing HID link, not a new BLE link.
        esp_bt_uuid_t uuid = {};
        uuid.len = ESP_UUID_LEN_16;
        uuid.uuid.uuid16 = 0x2a00;
        if (esp_ble_gattc_read_by_type(clientIf, nameConnection, 1, UINT16_MAX,
                                      &uuid, ESP_GATT_AUTH_REQ_MITM) != ESP_OK) {
            dbgPrint("[BLE] Host-name read request failed\n");
        }
    } else if (event == ESP_GATTC_READ_CHAR_EVT &&
               param->read.conn_id == nameConnection) {
        if (param->read.status == ESP_GATT_OK && param->read.value_len > 0 &&
            authenticated.load() && connected.load()) {
            char name[sizeof(peerName)] = {};
            size_t length = min((size_t)param->read.value_len, sizeof(name) - 1);
            for (size_t i = 0; i < length; ++i) {
                uint8_t c = param->read.value[i];
                name[i] = c >= 32 && c < 127 ? c : '?';
            }
            portENTER_CRITICAL(&peerNameMux);
            memcpy(peerName, name, sizeof(peerName));
            portEXIT_CRITICAL(&peerNameMux);
            esp_bd_addr_t address;
            portENTER_CRITICAL(&addressMux);
            memcpy(address, bondedAddress, sizeof(address));
            portEXIT_CRITICAL(&addressMux);
            bleBondsRecordName(address, name);
        } else {
            dbgPrint("[BLE] Host does not expose a readable Device Name\n");
        }
        // Keep the virtual client until the host disconnects: closing the
        // only GATT client can also terminate the physical HID connection.
    } else if (event == ESP_GATTC_DISCONNECT_EVT &&
               param->disconnect.conn_id == nameConnection) {
        nameConnection = UINT16_MAX;
    }
}

// Standard keyboard input report: modifiers, reserved byte, six key codes.
static uint8_t reportMap[] = {
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01,
    0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x06,
    0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07,
    0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xc0
};

class KeyboardSecurity : public BLESecurityCallbacks {
    uint32_t onPassKeyRequest() override { return 0; }
    void onPassKeyNotify(uint32_t value) override { passkey.store(value); }
    bool onSecurityRequest() override { return pairingAllowed.load(); }
    bool onConfirmPIN(uint32_t) override { return false; }
    void onAuthenticationComplete(esp_ble_auth_cmpl_t result) override {
        if (!runtimeEnabled.load() || isBlockedPeer(result.bd_addr, true)) {
            if (esp_ble_gap_disconnect(result.bd_addr) != ESP_OK) {
                dbgPrint("[BLE] Could not disconnect rejected host\n");
            }
            return;
        }
        const uint8_t required = ESP_LE_AUTH_REQ_SC_MITM_BOND;
        authenticated.store(result.success &&
                            (result.auth_mode & required) == required);
        passkey.store(-1);
        if (authenticated.load()) {
            portENTER_CRITICAL(&addressMux);
            memcpy(bondedAddress, result.bd_addr, sizeof(bondedAddress));
            portEXIT_CRITICAL(&addressMux);
            BLE2902 *config = inputReport ? static_cast<BLE2902 *>(
                inputReport->getDescriptorByUUID(BLEUUID((uint16_t)0x2902))) : nullptr;
            if (config) {
                if (notificationWritten.load()) {
                    saveNotificationSetting(config->getNotifications());
                } else {
                    bool enabled;
                    if (bleBondsLoadNotifications(result.bd_addr, enabled))
                        config->setNotifications(enabled);
                }
            }
        }
        if (!authenticated.load()) {
            Serial.println("[BLE] Authentication failed or lacked MITM protection");
            esp_ble_gap_disconnect(result.bd_addr);
        } else if (nameClientIf != ESP_GATT_IF_NONE && connected.load() &&
                   !nameLookupRequested) {
            nameLookupRequested = true;
            if (esp_ble_gattc_open(nameClientIf, result.bd_addr,
                                   result.addr_type, true) != ESP_OK) {
                dbgPrint("[BLE] Host-name lookup request failed\n");
            }
        }
    }
};

class KeyboardServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer *server, esp_ble_gatts_cb_param_t *event) override {
        bool blocked = isBlockedPeer(event->connect.remote_bda, false);
        if (!runtimeEnabled.load() || blocked || server->getConnectedCount() != 0) {
            if (esp_ble_gap_disconnect(event->connect.remote_bda) != ESP_OK) {
                dbgPrint("[BLE] Could not disconnect rejected connection\n");
            }
        } else {
            portENTER_CRITICAL(&addressMux);
            memcpy(peerAddress, event->connect.remote_bda, sizeof(peerAddress));
            portEXIT_CRITICAL(&addressMux);
            authenticated.store(false);
            connected.store(true);
            notificationWritten.store(false);
            nameLookupRequested = false;
            clearPeerName();
        }
    }
    void onDisconnect(BLEServer *server, esp_ble_gatts_cb_param_t *event) override {
        portENTER_CRITICAL(&addressMux);
        bool matches = memcmp(event->disconnect.remote_bda, peerAddress, sizeof(peerAddress)) == 0;
        portEXIT_CRITICAL(&addressMux);
        if (!connected.load() || !matches) {
            if (advertisingEnabled.load() && !connected.load()) server->startAdvertising();
            return;
        }
        connected.store(false);
        authenticated.store(false);
        passkey.store(-1);
        clearPeerName();
        if (inputReport) {
            BLE2902 *config = static_cast<BLE2902 *>(
                inputReport->getDescriptorByUUID(BLEUUID((uint16_t)0x2902)));
            if (config) config->setNotifications(false);
        }
        if (advertisingEnabled.load() && server->getConnectedCount() <= 1) server->startAdvertising();
    }
};

static KeyboardSecurity securityCallbacks;
static KeyboardServerCallbacks serverCallbacks;

void bleKeyboardBegin(bool advertise) {
    if (bleServer) return;
    preferencesAvailable = bluetoothPrefs.begin("2fa-bt-control", false);
    if (!preferencesAvailable) {
        Serial.println("[BLE] Could not open Bluetooth state storage; Bluetooth disabled");
    }
    runtimeEnabled.store(preferencesAvailable && bluetoothPrefs.getBool("enabled", true));
    advertisingEnabled.store(advertise && runtimeEnabled.load());
    BLEDevice::init("2FA Gadget");
    String error;
    if (!bleBondsBegin(error)) dbgPrintf("[BLE] %s\n", error.c_str());
    BLEDevice::setCustomGapHandler(keyboardGapEvent);
    pairingAllowed.store(advertise && runtimeEnabled.load());
    BLEDevice::setCustomGattcHandler(hostNameEvent);
    if (esp_ble_gattc_app_register(NAME_CLIENT_APP_ID) != ESP_OK) {
        dbgPrint("[BLE] Host-name client registration request failed\n");
    }
    BLEDevice::setSecurityCallbacks(&securityCallbacks);
    BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);
    BLESecurity security;
    security.setCapability(ESP_IO_CAP_OUT);
    security.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
    security.setKeySize(16);
    security.setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    security.setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);

    BLEServer *server = BLEDevice::createServer();
    bleServer = server;
    server->setCallbacks(&serverCallbacks);
    hidDevice = new BLEHIDDevice(server);
    inputReport = hidDevice->inputReport(1);
    inputReport->setCallbacks(&keyboardReportCallbacks);
    inputReport->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
    BLEDescriptor *clientConfig = inputReport->getDescriptorByUUID(BLEUUID((uint16_t)0x2902));
    if (clientConfig) {
        clientConfig->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM |
                                           ESP_GATT_PERM_WRITE_ENC_MITM);
        clientConfig->setCallbacks(&keyboardConfigCallbacks);
    }
    hidDevice->manufacturer()->setValue("2FA Gadget");
    hidDevice->pnp(2, 0, 0, 1);
    hidDevice->hidInfo(0, 1);
    hidDevice->reportMap(reportMap, sizeof(reportMap));
    hidDevice->deviceInfo()->start();
    hidDevice->hidService()->start();
    int initialBattery = batteryPercent();
    if (initialBattery >= 0) {
        hidDevice->batteryService()->start();
        hidDevice->setBatteryLevel(initialBattery);
        lastBatteryLevel = initialBattery;
    }
    BLEAdvertising *advertising = server->getAdvertising();
    advertising->setAppearance(HID_KEYBOARD);
    advertising->addServiceUUID(hidDevice->hidService()->getUUID());
    if (advertisingEnabled.load()) advertising->start();
}

bool bleKeyboardReady() {
    return runtimeEnabled.load() && authenticated.load() && connected.load() && bleServer &&
           bleServer->getConnectedCount() == 1;
}

bool bleKeyboardInputReady() {
    if (!bleKeyboardReady() || !inputReport) return false;
    BLE2902 *config = static_cast<BLE2902 *>(
        inputReport->getDescriptorByUUID(BLEUUID((uint16_t)0x2902)));
    return config && config->getNotifications();
}

bool bleKeyboardEnabled() { return runtimeEnabled.load(); }

bool bleKeyboardSetEnabled(bool enabled, String &error) {
    if (!bleServer || !preferencesAvailable) {
        error = "Bluetooth storage unavailable";
        return false;
    }
    if (runtimeEnabled.load() == enabled) return true;
    if (bluetoothPrefs.putBool("enabled", enabled) != 1) {
        error = "Could not save Bluetooth state";
        return false;
    }
    runtimeEnabled.store(enabled);
    advertisingEnabled.store(enabled);
    pairingAllowed.store(enabled);
    blockPrevious.store(false);
    if (enabled) {
        if (!connected.load()) bleServer->startAdvertising();
    } else {
        esp_err_t stopResult = esp_ble_gap_stop_advertising();
        esp_bd_addr_t address;
        portENTER_CRITICAL(&addressMux);
        memcpy(address, peerAddress, sizeof(address));
        portEXIT_CRITICAL(&addressMux);
        if (connected.load() && esp_ble_gap_disconnect(address) != ESP_OK) {
            error = "Bluetooth off; disconnect failed";
            return false;
        }
        if (stopResult != ESP_OK) {
            error = "Bluetooth off; advertising stop failed";
            return false;
        }
    }
    return true;
}

bool bleKeyboardStartPairing(String &error) {
    if (!bleKeyboardSetEnabled(true, error)) return false;
    if (connected.load()) {
        esp_bd_addr_t address, identity;
        portENTER_CRITICAL(&addressMux);
        memcpy(address, peerAddress, sizeof(address));
        memcpy(identity, bondedAddress, sizeof(identity));
        portEXIT_CRITICAL(&addressMux);
        portENTER_CRITICAL(&blockedMux);
        memcpy(blockedAddress, address, sizeof(blockedAddress));
        blockedIdentityValid = authenticated.load();
        if (blockedIdentityValid) {
            memcpy(blockedIdentity, identity, sizeof(blockedIdentity));
        }
        blockStarted.store(millis());
        blockPrevious.store(true);
        portEXIT_CRITICAL(&blockedMux);
        if (esp_ble_gap_disconnect(address) != ESP_OK) {
            blockPrevious.store(false);
            error = "Could not disconnect Bluetooth host";
            return false;
        }
    } else {
        blockPrevious.store(false);
        bleServer->startAdvertising();
    }
    return true;
}

String bleKeyboardPeerName() {
    if (!bleKeyboardReady()) return "";
    char name[sizeof(peerName)];
    portENTER_CRITICAL(&peerNameMux);
    memcpy(name, peerName, sizeof(name));
    portEXIT_CRITICAL(&peerNameMux);
    return String(name);
}

bool bleKeyboardWrite(uint8_t character) {
    uint8_t key, modifiers;
    if (!bleKeyboardInputReady() ||
        !bleKeyForCharacter(character, key, modifiers)) return false;
    uint8_t report[8] = {modifiers, 0, key};
    inputReport->setValue(report, sizeof(report));
    reportAccepted.store(false);
    inputReport->notify();
    bool pressAccepted = reportAccepted.load();
    delay(10);
    memset(report, 0, sizeof(report));
    inputReport->setValue(report, sizeof(report));
    reportAccepted.store(false);
    inputReport->notify();
    return pressAccepted && reportAccepted.load() && bleKeyboardReady();
}
int32_t bleKeyboardPasskey() { return passkey.load(); }
void bleKeyboardSetPairingAllowed(bool allowed) {
    pairingAllowed.store(allowed && advertisingEnabled.load());
}
void bleKeyboardUpdateBattery() {
    if (!hidDevice || lastBatteryLevel < 0) return;
    int level = batteryPercent();
    if (level >= 0 && level != lastBatteryLevel) {
        hidDevice->setBatteryLevel(level);
        lastBatteryLevel = level;
    }
}
#else
void bleKeyboardBegin(bool) {}
bool bleKeyboardReady() { return false; }
bool bleKeyboardInputReady() { return false; }
bool bleKeyboardEnabled() { return false; }
bool bleKeyboardSetEnabled(bool, String &error) { error = "Bluetooth not compiled"; return false; }
bool bleKeyboardStartPairing(String &error) { error = "Bluetooth not compiled"; return false; }
String bleKeyboardPeerName() { return ""; }
bool bleKeyboardWrite(uint8_t) { return false; }
int32_t bleKeyboardPasskey() { return -1; }
void bleKeyboardSetPairingAllowed(bool) {}
void bleKeyboardUpdateBattery() {}
#endif
