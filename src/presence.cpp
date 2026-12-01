#include "console.h"
#include "presence.h"
#include "config.h"

#include <NimBLEDevice.h>
#include <mbedtls/aes.h>
#include <algorithm>

// How it works:
// iPhones advertise constantly from a Resolvable Private Address (RPA) that changes every ~15 min.
// An RPA is 3 random bytes (prand) + 3 hash bytes, where hash = AES128(IRK, prand) truncated.
// Pairing once gives us the phone's IRK, so we can check whether any RPA we hear belongs to it.
// NimBLE also gives the IRK to the BLE controller, which then often resolves the RPA itself and
// reports the phone's permanent identity address instead, so we match on that too.

namespace presence {
namespace {

constexpr int MAX_PHONES = 4;
constexpr uint32_t PAIRING_WINDOW_MS = 120000;
const char* PAIR_SERVICE_UUID = "FFE0";
const char* PAIR_CHAR_UUID    = "FFE1";

constexpr int MAX_SAMPLES = 64;  // ring buffer of recent RSSI readings, covers RSSI_WINDOW_MS

struct Phone {
    mbedtls_aes_context aes;
    uint8_t  identity[6];     // the phone's permanent address, from the bond
    uint8_t  lastAddr[6];     // cache: skip AES if we see the same RPA again
    int8_t   samples[MAX_SAMPLES];
    uint32_t sampleMs[MAX_SAMPLES];
    int      head, count;
    int      lastRaw;
    uint32_t lastSeenMs;
    bool     seen;
};

Phone phones[MAX_PHONES];
int phoneCount = 0;
SemaphoreHandle_t lock;  // guards phones[]: written from loop() and the BLE task

// Scan statistics for the rssi log, to tell "not scanning" apart from "phone not recognized".
uint32_t packetCount = 0, rpaCount = 0;

bool logging = false;

// Median of the readings from the last RSSI_WINDOW_MS. BLE RSSI jumps around by tens of dB
// (reflections, the 3 advertising channels, your body), and a median ignores those spikes.
// Call with the lock held. Returns INT16_MIN if there are no recent readings.
int medianRssi(const Phone& p, uint32_t now, int* samplesUsed = nullptr) {
    int8_t recent[MAX_SAMPLES];
    int n = 0;
    for (int i = 0; i < p.count; i++) {
        if (now - p.sampleMs[i] <= RSSI_WINDOW_MS) recent[n++] = p.samples[i];
    }
    if (samplesUsed) *samplesUsed = n;
    if (n == 0) return INT16_MIN;
    std::sort(recent, recent + n);
    return recent[n / 2];
}
bool pairing = false;
uint32_t pairingStartMs = 0;

bool rpaMatches(Phone& p, const uint8_t* addr) {
    // addr is little-endian: addr[0..2] = hash, addr[3..5] = prand
    uint8_t in[16] = {0}, out[16];
    in[13] = addr[5];
    in[14] = addr[4];
    in[15] = addr[3];
    mbedtls_aes_crypt_ecb(&p.aes, MBEDTLS_AES_ENCRYPT, in, out);
    return out[13] == addr[2] && out[14] == addr[1] && out[15] == addr[0];
}

void reloadIrks() {
    // Read keys from NVS first, then swap the table under the lock.
    uint8_t irks[MAX_PHONES][16];
    uint8_t identities[MAX_PHONES][6];
    int count = 0;
    int bonds = NimBLEDevice::getNumBonds();
    for (int i = 0; i < bonds && count < MAX_PHONES; i++) {
        NimBLEAddress addr = NimBLEDevice::getBondedAddress(i);
        ble_store_key_sec key{};
        key.peer_addr = *addr.getBase();
        ble_store_value_sec val{};
        if (ble_store_read_peer_sec(&key, &val) != 0 || !val.irk_present) {
            console.printf("[ble] bond %s has no IRK, skipping\n", addr.toString().c_str());
            continue;
        }
        // NimBLE stores the IRK little-endian; AES wants it big-endian.
        for (int b = 0; b < 16; b++) irks[count][b] = val.irk[15 - b];
        memcpy(identities[count], addr.getVal(), 6);
        console.printf("[ble] phone%d identity %s\n", count, addr.toString().c_str());
        count++;
    }

    xSemaphoreTake(lock, portMAX_DELAY);
    for (int i = 0; i < phoneCount; i++) mbedtls_aes_free(&phones[i].aes);
    for (int i = 0; i < count; i++) {
        Phone& p = phones[i];
        memcpy(p.identity, identities[i], 6);
        memset(p.lastAddr, 0, sizeof(p.lastAddr));
        p.head = p.count = 0;
        p.seen = false;
        mbedtls_aes_init(&p.aes);
        mbedtls_aes_setkey_enc(&p.aes, irks[i], 128);
    }
    phoneCount = count;
    xSemaphoreGive(lock);
    console.printf("[ble] %d known phone(s)\n", count);
}

class ScanCallbacks : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* dev) override {
        const NimBLEAddress& a = dev->getAddress();
        const uint8_t* addr = a.getVal();
        // Top bits 01 = resolvable private address
        bool isRpa = a.getType() == BLE_ADDR_RANDOM && (addr[5] & 0xC0) == 0x40;

        int rssi = dev->getRSSI();
        uint32_t now = millis();
        xSemaphoreTake(lock, portMAX_DELAY);
        packetCount++;
        if (isRpa) rpaCount++;
        for (int i = 0; i < phoneCount; i++) {
            Phone& p = phones[i];
            bool match = memcmp(p.identity, addr, 6) == 0 || memcmp(p.lastAddr, addr, 6) == 0 ||
                         (isRpa && rpaMatches(p, addr));
            if (!match) continue;

            memcpy(p.lastAddr, addr, 6);
            p.samples[p.head] = rssi;
            p.sampleMs[p.head] = now;
            p.head = (p.head + 1) % MAX_SAMPLES;
            if (p.count < MAX_SAMPLES) p.count++;
            p.lastRaw = rssi;
            p.lastSeenMs = now;
            p.seen = true;
            break;
        }
        xSemaphoreGive(lock);
    }

    void onScanEnd(const NimBLEScanResults&, int) override {
        NimBLEDevice::getScan()->start(0, false, true);
    }
};

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
        console.printf("[ble] connected: %s\n", info.getAddress().toString().c_str());
    }

    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int reason) override {
        console.printf("[ble] disconnected (reason %d)\n", reason);
        if (pairing) NimBLEDevice::getAdvertising()->start();
    }

    void onAuthenticationComplete(NimBLEConnInfo& info) override {
        if (!info.isBonded()) {
            console.println("[ble] pairing failed");
            return;
        }
        console.println("[ble] paired! you can close the app now");
        pairing = false;
        NimBLEDevice::getAdvertising()->stop();
        reloadIrks();
    }
};

ScanCallbacks scanCallbacks;
ServerCallbacks serverCallbacks;

}  // namespace

void begin(bool pairingMode) {
    lock = xSemaphoreCreateMutex();
    NimBLEDevice::init(DEVICE_NAME);
    // Bond, no MITM (we have no display/keyboard), secure connections.
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    // Ask the phone to hand over its identity key (IRK) during pairing.
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

    // A characteristic that requires encryption: reading it makes iOS show the pairing prompt.
    NimBLEServer* server = NimBLEDevice::createServer();
    server->setCallbacks(&serverCallbacks);
    server->advertiseOnDisconnect(false);
    NimBLEService* svc = server->createService(PAIR_SERVICE_UUID);
    NimBLECharacteristic* chr =
        svc->createCharacteristic(PAIR_CHAR_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC);
    chr->setValue("paired");
    server->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setName(DEVICE_NAME);
    adv->addServiceUUID(PAIR_SERVICE_UUID);

    reloadIrks();

    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&scanCallbacks, true);  // true = report every packet, not just new devices
    scan->setActiveScan(false);
    // WiFi and BLE share one radio: scan 60% of the time and leave the rest to WiFi, otherwise the
    // web app becomes slow. Lower BLE_SCAN_WINDOW_MS if the web app is still sluggish.
    scan->setInterval(100);
    scan->setWindow(BLE_SCAN_WINDOW_MS);
    scan->setMaxResults(0);  // don't store results, we only need the callback
    scan->start(0, false, true);

    if (pairingMode || phoneCount == 0) startPairing();
}

int filteredRssi() {
    int best = INT16_MIN;
    uint32_t now = millis();
    xSemaphoreTake(lock, portMAX_DELAY);
    for (int i = 0; i < phoneCount; i++) best = max(best, medianRssi(phones[i], now));
    xSemaphoreGive(lock);
    return best;
}

uint32_t msSinceSeen() {
    uint32_t now = millis(), best = UINT32_MAX;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (int i = 0; i < phoneCount; i++) {
        if (phones[i].seen && now - phones[i].lastSeenMs < best) best = now - phones[i].lastSeenMs;
    }
    xSemaphoreGive(lock);
    return best;
}

int knownPhoneCount() { return phoneCount; }

bool isPairing() { return pairing; }

void startPairing() {
    pairing = true;
    pairingStartMs = millis();
    NimBLEDevice::getAdvertising()->start();
    console.printf("[ble] PAIRING MODE for %lus: open nRF Connect/LightBlue on the iPhone, "
                  "connect to \"%s\" and read characteristic %s\n",
                  PAIRING_WINDOW_MS / 1000, DEVICE_NAME, PAIR_CHAR_UUID);
}

void forgetAll() {
    NimBLEDevice::deleteAllBonds();
    reloadIrks();
    console.println("[ble] all bonds deleted. Also 'Forget This Device' on the iPhone (Settings > Bluetooth)");
}

void setLogging(bool on) { logging = on; }

void logTick() {
    if (pairing && millis() - pairingStartMs > PAIRING_WINDOW_MS) {
        pairing = false;
        NimBLEDevice::getAdvertising()->stop();
        console.println("[ble] pairing window closed");
    }

    static uint32_t lastLog = 0, lastStats = 0;
    if (!logging || millis() - lastLog < 250) return;
    lastLog = millis();

    if (millis() - lastStats >= 2000) {
        lastStats = millis();
        xSemaphoreTake(lock, portMAX_DELAY);
        uint32_t packets = packetCount, rpas = rpaCount;
        packetCount = rpaCount = 0;
        xSemaphoreGive(lock);
        console.printf("scan: %lu packets/s from all devices (%lu private)\n", packets / 2, rpas / 2);
    }
    for (int i = 0; i < phoneCount; i++) {
        uint32_t now = millis();
        int n;
        xSemaphoreTake(lock, portMAX_DELAY);
        bool seen = phones[i].seen;
        int raw = phones[i].lastRaw;
        int median = medianRssi(phones[i], now, &n);
        uint32_t age = now - phones[i].lastSeenMs;
        xSemaphoreGive(lock);
        if (!seen) console.printf("phone%d: not seen yet\n", i);
        else if (n == 0) console.printf("phone%d: no packets for %lums\n", i, age);
        else console.printf("phone%d: filtered=%d (median of %d) raw=%d\n", i, median, n, raw);
    }
}

}  // namespace presence
