#pragma once
#include <Arduino.h>
#include <vector>
#include "config.h"

struct BleBond {
    String address;
    String name;
    bool isDefault;
};

bool bleBondsBegin(String &error);
bool bleBondsList(std::vector<BleBond> &bonds, String &error);
bool bleBondsSetDefault(const String &address, String &error);
bool bleBondsDelete(const String &address, String &error);
void bleBondsRecordName(const uint8_t *address, const char *name);
bool bleBondsLoadNotifications(const uint8_t *address, bool &enabled);
void bleBondsSaveNotifications(const uint8_t *address, bool enabled);

#if ENABLE_BLUETOOTH
#include <esp_gap_ble_api.h>
void bleBondsGapEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param);
#endif
