#include "ble_bonds.h"
#include "debug_log.h"
#include <cstring>

#if ENABLE_BLUETOOTH
#include <Preferences.h>
#include <atomic>

static Preferences metadata;
static bool initialized = false;
static std::atomic<int> deletionStatus(-1);
static std::atomic<bool> deleting(false);
static esp_bd_addr_t deletingAddress = {};

static String formatAddress(const uint8_t *address, char keyPrefix = '\0') {
    char text[18];
    if (keyPrefix) {
        snprintf(text, sizeof(text), "%c%02X%02X%02X%02X%02X%02X",
                 keyPrefix, address[0], address[1], address[2], address[3], address[4], address[5]);
    } else {
        snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X",
                 address[0], address[1], address[2], address[3], address[4], address[5]);
    }
    return String(text);
}

static int hexDigit(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

static bool parseAddress(const String &text, uint8_t *address) {
    if (text.length() != 17) return false;
    for (size_t i = 0; i < 6; ++i) {
        int high = hexDigit(text[i * 3]), low = hexDigit(text[i * 3 + 1]);
        if (high < 0 || low < 0 || (i < 5 && text[i * 3 + 2] != ':')) return false;
        address[i] = (high << 4) | low;
    }
    return true;
}

bool bleBondsBegin(String &error) {
    if (initialized) return true;
    initialized = metadata.begin("2fa-ble", false);
    if (!initialized) error = "Could not open Bluetooth preferences";
    return initialized;
}

bool bleBondsList(std::vector<BleBond> &bonds, String &error) {
    bonds.clear();
    if (!initialized) { error = "Bluetooth preferences unavailable"; return false; }
    int count = esp_ble_get_bond_device_num();
    if (count < 0) { error = "Could not read Bluetooth bond count"; return false; }
    std::vector<esp_ble_bond_dev_t> stored(count);
    if (count && esp_ble_get_bond_device_list(&count, stored.data()) != ESP_OK) {
        error = "Could not read Bluetooth pairings";
        return false;
    }
    if (count < 0 || (size_t)count > stored.size()) {
        error = "Pairings changed while reading; refresh the list";
        return false;
    }
    String preferred = metadata.getString("default", "");
    for (int i = 0; i < count; ++i) {
        String address = formatAddress(stored[i].bd_addr);
        String key = formatAddress(stored[i].bd_addr, 'n');
        bonds.push_back({address, metadata.getString(key.c_str(), ""), address == preferred});
    }
    return true;
}

static bool findBond(const String &text, uint8_t *address, String &error) {
    if (!parseAddress(text, address)) { error = "Invalid Bluetooth address"; return false; }
    std::vector<BleBond> bonds;
    if (!bleBondsList(bonds, error)) return false;
    String canonical = formatAddress(address);
    for (const auto &bond : bonds) {
        if (bond.address == canonical) return true;
    }
    error = "Paired device no longer exists";
    return false;
}

bool bleBondsSetDefault(const String &address, String &error) {
    if (!initialized) { error = "Bluetooth preferences unavailable"; return false; }
    if (address.length() == 0) {
        if (metadata.isKey("default") && !metadata.remove("default")) {
            error = "Could not clear default device";
            return false;
        }
        return true;
    }
    esp_bd_addr_t parsed;
    if (!findBond(address, parsed, error)) return false;
    if (!metadata.putString("default", formatAddress(parsed))) {
        error = "Could not save default device";
        return false;
    }
    return true;
}

void bleBondsGapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
    if (event == ESP_GAP_BLE_REMOVE_BOND_DEV_COMPLETE_EVT && deleting.load() &&
        memcmp(param->remove_bond_dev_cmpl.bd_addr, deletingAddress,
               sizeof(deletingAddress)) == 0) {
        deletionStatus.store(param->remove_bond_dev_cmpl.status);
    }
}

bool bleBondsDelete(const String &address, String &error) {
    esp_bd_addr_t parsed;
    if (!findBond(address, parsed, error)) return false;
    memcpy(deletingAddress, parsed, sizeof(parsed));
    deletionStatus.store(-1);
    deleting.store(true);
    esp_err_t result = esp_ble_remove_bond_device(parsed);
    unsigned long start = millis();
    while (result == ESP_OK && deletionStatus.load() == -1 &&
           millis() - start < 2000) delay(10);
    deleting.store(false);
    if (result != ESP_OK || deletionStatus.load() != ESP_BT_STATUS_SUCCESS) {
        error = "Bluetooth deletion failed or timed out; refresh the pairings list";
        return false;
    }
    String canonical = formatAddress(parsed);
    if (metadata.getString("default", "") == canonical &&
        !bleBondsSetDefault("", error)) return false;
    String key = formatAddress(parsed, 'n');
    if (metadata.isKey(key.c_str()) && !metadata.remove(key.c_str())) {
        error = "Pairing deleted, but its cached name could not be removed";
        return false;
    }
    key = formatAddress(parsed, 'c');
    if (metadata.isKey(key.c_str()) && !metadata.remove(key.c_str())) {
        error = "Pairing deleted, but its keyboard setting could not be removed";
        return false;
    }
    return true;
}

void bleBondsRecordName(const uint8_t *address, const char *name) {
    if (!name[0]) return;
    if (!initialized) { dbgPrint("[BLE] Cannot cache host name: preferences unavailable\n"); return; }
    String key = formatAddress(address, 'n');
    if (!metadata.putString(key.c_str(), name)) {
        dbgPrint("[BLE] Could not cache paired host name\n");
    }
}

bool bleBondsLoadNotifications(const uint8_t *address, bool &enabled) {
    if (!initialized) {
        dbgPrint("[BLE] Cannot load keyboard notification setting\n");
        return false;
    }
    String key = formatAddress(address, 'c');
    if (!metadata.isKey(key.c_str())) return false;
    enabled = metadata.getBool(key.c_str(), false);
    return true;
}

void bleBondsSaveNotifications(const uint8_t *address, bool enabled) {
    if (!initialized) {
        dbgPrint("[BLE] Cannot save keyboard notification setting\n");
        return;
    }
    String key = formatAddress(address, 'c');
    if (metadata.putBool(key.c_str(), enabled) != 1) {
        dbgPrint("[BLE] Could not save keyboard notification setting\n");
    }
}
#else
bool bleBondsBegin(String &error) { error = "Bluetooth is disabled"; return false; }
bool bleBondsList(std::vector<BleBond> &, String &error) { error = "Bluetooth is disabled"; return false; }
bool bleBondsSetDefault(const String &, String &error) { error = "Bluetooth is disabled"; return false; }
bool bleBondsDelete(const String &, String &error) { error = "Bluetooth is disabled"; return false; }
void bleBondsRecordName(const uint8_t *, const char *) {}
bool bleBondsLoadNotifications(const uint8_t *, bool &) { return false; }
void bleBondsSaveNotifications(const uint8_t *, bool) {}
#endif
