// ============================================================================
// ESP32 Fingerprint Scanner with ESP-NOW Control
// Sensor: AS608
// ============================================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_now.h>
#include <HTTPClient.h>
#include <Adafruit_Fingerprint.h>
#include <ArduinoJson.h>
#include <time.h>
#include <ArtronShop_LineMessaging.h>

#define LINE_TOKEN "MTWO6k9TZqOdNbBrXVTaPxa3BiuqzhxKXo/En5q5CIMhhq1+i+8hvvP+cDdhmzOpfUWRkahAA1vJzovMnr6jxhsHj9KS/Pmp0R8zNKUcAh3vksjW7TTl7ZhVTS5ZHADNZV6wEJRoTE9bcVg3iEnbWwdB04t89/1O/w1cDnyilFU=" // Channel access token
#define LINE_DESTINATION_ID "C42ea900f42799070f2503a3b449d943a" // User ID or Group ID


// ============================================================================
// CONFIGURATION
// ============================================================================

// WiFi Settings (for HTTP requests)
const char* WIFI_SSID = "RMUTK-908";
const char* WIFI_PASSWORD = "@rmutk908";

// Google Apps Script Web App URL - แทนที่ด้วย URL ใหม่จาก Deploy
const char* GOOGLE_SCRIPT_URL = "https://script.google.com/macros/s/AKfycbyFVmAv1UgscfTV-Vx_JT4woYvjXDEWRR2C8cWx67GvCIF8O7L-utlXx-LXe1-u99658w/exec";

// Hardware Serial for AS608 (use Serial2 on ESP32)
#define FINGER_RX 16
#define FINGER_TX 17
#define FINGER2_RX 4
#define FINGER2_TX 5

#define BUZZER_PIN 21
#define RELAY_PIN 26
#define UNLOCK_BUTTON_PIN 13

// Relay Timer
unsigned long relayTimer = 0;
bool relayActive = false;
const unsigned long RELAY_DURATION = 3000; // 3 seconds unlock

HardwareSerial mySerial(2);
HardwareSerial mySerial2(1); // Second UART
Adafruit_Fingerprint finger = Adafruit_Fingerprint(&mySerial);
Adafruit_Fingerprint finger2 = Adafruit_Fingerprint(&mySerial2);



// ESP-NOW Settings
uint8_t remoteMac[] = {0x88, 0x57, 0x21, 0xAE, 0xA6, 0x90}; // Remote MAC Address

typedef struct struct_message {
  char command[32];
  int userId;
  char userName[50];
  bool isPresent;
  char message[100];  // เพิ่มฟิลด์สำหรับข้อความ
  int step;           // เพิ่มฟิลด์สำหรับขั้นตอน
} struct_message;

struct_message incomingData;
struct_message outgoingData;

// No in-memory user database - use API calls instead

// API Settings
const char* API_BASE_URL = "https://shimon.kritsa0.xyz/api";

// System State
enum SystemMode {
  MODE_VERIFY,      // ตรวจสอบลายนิ้วมือ
  MODE_ENROLL,      // ลงทะเบียนลายนิ้วมือใหม่
  MODE_DELETE       // ลบลายนิ้วมือ
};

// Local User Storage Removed for 4-digit support
// We rely on ID only for core operations. Names are handled by Remote or API.

// User users[128]; // REMOVED

SystemMode currentMode = MODE_VERIFY;
int enrollID = 1;  // ID สำหรับลงทะเบียน
int deleteID = 1;  // ID สำหรับลบ

// Global enrollment state
bool isEnrolling = false;
bool enrollmentCancelled = false;
unsigned long lastEnrollmentFinishTime = 0; // New cooldown timer
volatile bool dataReceived = false; // Flag to indicate new data from ISR

// WiFi Reconnection Timer
unsigned long lastWiFiCheck = 0;
const unsigned long WIFI_CHECK_INTERVAL = 30000; // 30 seconds

// FreeRTOS Handles
TaskHandle_t networkTaskHandle = NULL;
SemaphoreHandle_t taskMutex = NULL;
SemaphoreHandle_t sensorMutex = NULL;



// ============================================================================
// FUNCTION DECLARATIONS
// ============================================================================
void initWiFi();
void checkWiFiStatus();
void initESPNow();
void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len);
void onDataSent(const uint8_t *mac_addr, esp_now_send_status_t status);
void handleCommand(const char* cmd);
void verifyFingerprint();
void enrollFingerprint();
void deleteFingerprint(int id);
void sendToGoogleSheets(int fingerprintId, String userName, String status, int confidence);
void playBuzzer(int duration);
void sendUserListToRemote();
void toggleUserPresence(int userId);
int findUserByFingerprintId(int fpId);
void addUser(int fpId, const char* name);
void listAllFingerprints();
void emptyDatabase();
uint8_t getFingerprintEnroll(int id);
uint8_t getFingerprintEnrollWithStatus(int id);
void sendEnrollmentStatus(const char* command, int fpId, const char* message, int step);
int getFingerprintIDez();
void syncUsers(); // Function to sync users from cloud

// HTTP Client Functions (for cloud verification only)
String httpRequest(String method, String url, String payload = "");

// Background Task Function Prototype
void addBackgroundTask(const String& type, const String& url, const String& payload, const String& method);

// Missing Prototypes
void handleRemoteEnrollment(int fingerprintId, String userName);
void handleCloudVerifyResponse(String payload);
// Custom function to copy model from one sensor to another using raw Serial
bool copyModel(HardwareSerial& srcSer, HardwareSerial& dstSer);
void handleRemoteEnrollment(int fingerprintId, String userName);
void handleCloudVerifyResponse(String payload);
void unlockDoor();
String extractFingerprintTemplate(Adafruit_Fingerprint* fp);
void checkSensor(Adafruit_Fingerprint* fp, int id);

// ============================================================================
// WIFI FUNCTIONS
// ============================================================================

// Custom Copy Function Implementation
// Helper for checksum calculation
uint16_t getReply(HardwareSerial& ser, uint8_t packet[], uint16_t timeout = 1000) {
    uint16_t replyLength = 0;
    unsigned long timer = millis();
    while (millis() - timer < timeout) {
        if (ser.available()) {
            packet[replyLength] = ser.read();
            replyLength++;
            if (replyLength >= 9 && packet[0] == 0xEF && packet[1] == 0x01) {
                 if (replyLength >= 12) return replyLength;
            }
        }
    }
    return 0;
}

bool copyModel(HardwareSerial& srcSer, HardwareSerial& dstSer) {
    Serial.println("🔄 Starting Raw Model Sync...");
    
    // 1. Send UpChar (0x08) to Source (Buffer 1)
    uint8_t cmdUpChar[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x08, 0x01, 0x00, 0x0E};
    srcSer.write(cmdUpChar, sizeof(cmdUpChar));
    
    uint8_t reply[20];
    int len = getReply(srcSer, reply);
    if (len < 12 || reply[9] != 0x00) {
        Serial.println("❌ Source UpChar failed");
        return false;
    }
    
    Serial.println("✅ Source ready to transmit...");
    
    // Send DownChar (0x09) to Destination (Buffer 1)
    uint8_t cmdDownChar[] = {0xEF, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x04, 0x09, 0x01, 0x00, 0x0F};
    dstSer.write(cmdDownChar, sizeof(cmdDownChar));
    
    len = getReply(dstSer, reply);
    if (len < 12 || reply[9] != 0x00) {
        Serial.println("❌ Dest DownChar failed");
        return false;
    }
    
    Serial.println("✅ Dest ready to receive...");
    
    // Forward data packet by packet
    int bytesReceived = 0;
    unsigned long timer = millis();
    
    while (bytesReceived < 512 && (millis() - timer < 3000)) {
        if (srcSer.available() >= 9) { // Header size
             uint8_t hdr[9];
             srcSer.readBytes(hdr, 9);
             
             if (hdr[0] != 0xEF || hdr[1] != 0x01) continue;
             
             uint16_t pkgLen = (hdr[7] << 8) | hdr[8];
             
             uint8_t data[pkgLen];
             srcSer.readBytes(data, pkgLen);
             
             dstSer.write(hdr, 9);
             dstSer.write(data, pkgLen);
             
             bytesReceived += (pkgLen - 2);
             Serial.printf("   > Forwarded packet (%d bytes payload)\n", pkgLen - 2);
             timer = millis(); 
        }
    }
    
    Serial.printf("🔄 Total bytes transferred: %d\n", bytesReceived);
    return (bytesReceived >= 512);
}

void initWiFi() {
    Serial.println("📡 Connecting to WiFi...");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500);
        Serial.print(".");
        attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println();
        Serial.printf("✅ WiFi connected! IP: %s\n", WiFi.localIP().toString().c_str());
        
        // Configure NTP
        Serial.println("🕐 Syncing time with NTP...");
        configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");  // GMT+7 for Thailand
        
        // Wait for time sync
        time_t now = time(nullptr);
        int syncAttempts = 0;
        while (now < 8 * 3600 * 24 && syncAttempts < 10) {  // Wait until we have a valid time
            delay(1000);
            Serial.print(".");
            now = time(nullptr);
            syncAttempts++;
        }
        
        if (now > 8 * 3600 * 24) {
            Serial.println();
            struct tm timeinfo;
            localtime_r(&now, &timeinfo);
            Serial.printf("✅ Time synced: %04d-%02d-%02d %02d:%02d:%02d\n", 
                         timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                         timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
        } else {
            Serial.println();
            Serial.println("⚠️  Time sync failed, will use relative time");
        }
    } else {
        Serial.println();
        Serial.println("❌ WiFi connection failed");
    }
}

void checkWiFiStatus() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("⚠️  WiFi connection lost. Attempting Reconnect...");
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        Serial.println("📡 Reconnection command sent...");
    }
}

// ============================================================================
// ESP-NOW FUNCTIONS
// ============================================================================

void initESPNow() {
    // Print this device's MAC address
    Serial.print("📱 This device MAC Address: ");
    Serial.println(WiFi.macAddress());
    
    // Init ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("❌ Error initializing ESP-NOW");
        return;
    }
    
    Serial.println("✅ ESP-NOW initialized");
    
    // Register callbacks
    esp_now_register_recv_cb(onDataReceive);
    
    // Try new callback signature first (ESP32 Arduino Core 3.x)
    esp_err_t result = esp_now_register_send_cb((esp_now_send_cb_t)onDataSentNew);
    if (result != ESP_OK) {
        // Fallback to old signature (ESP32 Arduino Core 2.x)
        esp_now_register_send_cb((esp_now_send_cb_t)onDataSent);
    }
    
    // Add peer (remote)
    esp_now_peer_info_t peerInfo;
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, remoteMac, 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        Serial.println("⚠️  Failed to add peer (will use broadcast)");
    }
    
    Serial.println("🎯 Ready to receive commands from remote");
}

void onDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    // Silent callback - compatible with older ESP32 core
}

// New callback signature for ESP32 Arduino Core 3.x
void onDataSentNew(const wifi_tx_info_t *info, esp_now_send_status_t status) {
    // Silent callback - compatible with newer ESP32 core
}

void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    memcpy(&incomingData, data, sizeof(incomingData));
    dataReceived = true; // Set flag for loop to handle
}

// ============================================================================
// COMMAND HANDLER
// ============================================================================

void handleCommand(const char* cmd) {
    if (strcmp(cmd, "CALL") == 0) {
        // Remote call function - Short, Long, Short, Long, Short
        Serial.println("📞 Call function (Beep pattern: S-L-S-L-S)");
        
        const int LONG_BEEP_MS = 450;
        const int SHORT_BEEP_MS = 150;
        const int BEEP_PAUSE_MS = 200;
        
        // 1. Short
        playBuzzer(SHORT_BEEP_MS);
        delay(BEEP_PAUSE_MS);
        
        // 2. Long
        playBuzzer(LONG_BEEP_MS);
        delay(BEEP_PAUSE_MS);
        
        // 3. Short
        playBuzzer(SHORT_BEEP_MS);
        delay(BEEP_PAUSE_MS);
        
        // 4. Long
        playBuzzer(LONG_BEEP_MS);
        delay(BEEP_PAUSE_MS);
        
        // 5. Short
        playBuzzer(SHORT_BEEP_MS);
        
        // LINE Notification (Background Task)
        // LINE Notification REMOVED as per user request (Handled by Remote API call)
        /*
        if (WiFi.status() == WL_CONNECTED) {
            String msg = String(incomingData.userName) + " มีคนมาเรียก ออกไปพบหน่อย";
            // Add to background queue to avoid blocking ESP-NOW
            addBackgroundTask("LINE_NOTIFY_LIB", "", msg, "POST");
            Serial.println("📋 Queued LINE notification");
        }
        */
    }
    else if (strcmp(cmd, "NEXT") == 0) {
        Serial.println("➡️  Next user");
    }
    else if (strcmp(cmd, "PREV") == 0) {
        Serial.println("⬅️  Previous user");
    }
    else if (strcmp(cmd, "START_ENROLL") == 0) {
        // Remote-initiated enrollment
        int fingerprintId = incomingData.userId;
        String userName = String(incomingData.userName);
        
        Serial.printf("📝 Remote enrollment request: ID=%d, Name=%s\n", fingerprintId, userName.c_str());
        
        // Prevent re-triggering if already enrolling (due to redundant packets)
        if (isEnrolling) {
            Serial.println("⚠️  Ignoring redundant START_ENROLL command (Already enrolling)");
            return;
        }
        
        // Cooldown check (5 seconds after completion)
        if (millis() - lastEnrollmentFinishTime < 5000) {
            Serial.println("⏳ Ignoring START_ENROLL during cooldown period");
            return;
        }
        
        // Start enrollment immediately
        handleRemoteEnrollment(fingerprintId, userName);
    }
    else if (strcmp(cmd, "GET_USERS") == 0) {
        Serial.println("📋 User data now handled by Remote API calls");
    }
    else if (strcmp(cmd, "TOGGLE_PRESENCE") == 0) {
        Serial.println("🔄 No presence tracking (Google Sheets only)");
    }
    else if (strcmp(cmd, "REQ_AUTH") == 0) {
        // Security Check: Is Unlock Button Held?
        if (digitalRead(UNLOCK_BUTTON_PIN) == LOW) { // LOW = Pressed
             Serial.println("🔐 Auth Check: LOCKED (Button Held) -> OK");
             // Send AUTH_OK
             strcpy(outgoingData.command, "AUTH_OK");
             outgoingData.userId = 0;
             strcpy(outgoingData.userName, "System");
             strcpy(outgoingData.message, "Authorized");
             esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        } else {
             Serial.println("🔐 Auth Check: FAILED (Button Released)");
             // Send AUTH_FAIL
             strcpy(outgoingData.command, "AUTH_FAIL");
             outgoingData.userId = 0;
             strcpy(outgoingData.userName, "System");
             strcpy(outgoingData.message, "Hold Button 13");
             esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        }
    }
    else if (strcmp(cmd, "DELETE_ID") == 0) {
        int userId = incomingData.userId; // This is the User ID (0-99)
        Serial.printf("🗑️ Remote request to delete User ID Group: %d\n", userId);
        
        // Loop to delete all fingerprints in this group (User * 10 range)
        int startId = userId * 10;
        int endId = startId + 9;
        
        // Safety check / Sensor Limit (127)
        if (startId > 127) {
             Serial.println("❌ User ID out of sensor range");
             return;
        }
        if (endId > 127) endId = 127;
        
        Serial.printf("🗑️ Deleting range %d - %d\n", startId, endId);
        
        int deleteCount = 0;
        for (int i = startId; i <= endId; i++) {
             // We could check if it exists first, but deleteModel handles empty slots gracefully (returns error usually)
             // For speed, maybe we only try if we know it exists? 
             // But we don't track existence locally anymore.
             // Just try to delete? That might be 100 commands... slow.
             // Optimization: Only delete if verifyModel check passes? 
             // Fingerprint sensor delete is fast.
             
             // To avoid spamming log:
             // capture current level
             
             // Ideally we should rely on the sensor's "empty database" logic if checking existence is slow.
             // But verifyModel(id) takes time too.
             // ADT: deleteModel is fast enough.
             
             // Actually, let's just try to delete the most likely slots? 
             // Or maybe we assume they are sequential starting from 0?
             // Users might not fill 100 slots. Usually 1-3.
             // Maybe we can check "getTemplateCount" but that doesn't give IDs.
             // "loadModel(id)" checks existence.
             
             // Let's just loop.
             // Let's just loop.
             if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
                 uint8_t p = finger.deleteModel(i);
                 if (p == FINGERPRINT_OK) deleteCount++;
                 
                 // Delete from Sensor 2 as well
                 finger2.deleteModel(i);
                 xSemaphoreGive(sensorMutex);
             } else {
                 // Try anyway without mutex if failed? No, risky. 
                 // Just skip.
             }
        }
        
        Serial.printf("✅ Deleted %d fingerprints for User %d\n", deleteCount, userId);

        // Confirm deletion
        strcpy(outgoingData.command, "DELETE_OK");
        outgoingData.userId = userId;
        strcpy(outgoingData.userName, "System");
        strcpy(outgoingData.message, "Deleted");
        esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
    }
}

// ============================================================================
// FINGERPRINT FUNCTIONS
// ============================================================================

void verifyFingerprint() {
    Serial.println("👆 Place finger on sensor...");
    
    int result = getFingerprintIDez();
    
    if (result >= 0) {
        Serial.printf("✅ MATCH! ID: %d\n", result);
        Serial.println("🔓 Access Granted");
        
        // Send to Google Sheets (Name resolution handled by Script or just send User-ID)
        sendToGoogleSheets(result, "User-" + String(result), "granted", finger.confidence);
        
        // Notify Remote
        strcpy(outgoingData.command, "ACCESS_GRANTED");
        outgoingData.userId = result;
        snprintf(outgoingData.userName, sizeof(outgoingData.userName), "User-%d", result); // Temp name
        strcpy(outgoingData.message, "Access Granted"); // Action
        outgoingData.step = finger.confidence;
        
        // Send to Remote
        // Use broadcast or specific mac if updated
        esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        
        unlockDoor();
        
    } else if (result == -1) {
        Serial.println("❌ NO MATCH - Fingerprint not found");
        Serial.println("🔒 Access Denied");
        
        // Send denied log
        sendToGoogleSheets(-1, "Unknown", "DENIED", 0);
        
        // Notify Remote
        strcpy(outgoingData.command, "ACCESS_DENIED");
        outgoingData.userId = 0;
        strcpy(outgoingData.userName, "Unknown");
        strcpy(outgoingData.message, "Not Found");
        esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        
    } else {
        Serial.println("⚠️  Verification failed - Try again");
    }
}

int getFingerprintIDez() {
    uint8_t p = FINGERPRINT_NOFINGER;
    if (xSemaphoreTake(sensorMutex, (TickType_t) 100) == pdTRUE) {
        p = finger.getImage();
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_NOFINGER;
    }
    
    if (p != FINGERPRINT_OK) {
        if (p == FINGERPRINT_NOFINGER) {
            Serial.println("⏳ Waiting for finger...");
        } else {
            Serial.println("❌ Error reading image");
        }
        return -2;
    }
    
    Serial.println("📸 Image captured");
    
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.image2Tz();
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_PACKETRECIEVEERR;
    }
    if (p != FINGERPRINT_OK) {
        Serial.println("❌ Error converting image");
        return -2;
    }
    
    Serial.println("🔍 Searching database...");
    
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.fingerFastSearch();
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_PACKETRECIEVEERR;
    }
    if (p == FINGERPRINT_OK) {
        Serial.printf("✅ Found match! ID: %d, Confidence: %d\n", 
                     finger.fingerID, finger.confidence);
        return finger.fingerID;
    } else if (p == FINGERPRINT_NOTFOUND) {
        Serial.println("❌ No match found");
        return -1;
    } else {
        Serial.println("❌ Search error");
        return -2;
    }
}

void enrollFingerprint() {
    Serial.printf("📝 Enrolling fingerprint ID: %d\n", enrollID);
    Serial.println("👆 Place finger on sensor...");
    
    uint8_t result = getFingerprintEnroll(enrollID);
    
    if (result == FINGERPRINT_OK) {
        Serial.printf("✅ Successfully enrolled ID: %d\n", enrollID);
        enrollID++;
        if (enrollID > 9999) enrollID = 1;  // Reset to 1 after max
    } else {
        Serial.println("❌ Enrollment failed");
    }
}

uint8_t getFingerprintEnroll(int id) {
    int p = -1;
    
    // Step 1: Get first image
    Serial.println("👆 Place finger...");
    while (p != FINGERPRINT_OK) {
        p = finger.getImage();
        switch (p) {
            case FINGERPRINT_OK:
                Serial.println("📸 Image 1 captured");
                break;
            case FINGERPRINT_NOFINGER:
                delay(100);
                break;
            default:
                Serial.println("❌ Error capturing image 1");
                return p;
        }
    }
    
    p = finger.image2Tz(1);
    if (p != FINGERPRINT_OK) {
        Serial.println("❌ Error converting image 1");
        return p;
    }
    
    Serial.println("✋ Remove finger");
    delay(2000);
    
    p = 0;
    while (p != FINGERPRINT_NOFINGER) {
        p = finger.getImage();
        delay(100);
    }
    
    // Step 2: Get second image
    p = -1;
    Serial.println("👆 Place same finger again...");
    while (p != FINGERPRINT_OK) {
        p = finger.getImage();
        switch (p) {
            case FINGERPRINT_OK:
                Serial.println("📸 Image 2 captured");
                break;
            case FINGERPRINT_NOFINGER:
                delay(100);
                break;
            default:
                Serial.println("❌ Error capturing image 2");
                return p;
        }
    }
    
    p = finger.image2Tz(2);
    if (p != FINGERPRINT_OK) {
        Serial.println("❌ Error converting image 2");
        return p;
    }
    
    // Step 3: Create model
    Serial.println("🔄 Creating model...");
    p = finger.createModel();
    if (p != FINGERPRINT_OK) {
        Serial.println("❌ Error creating model");
        return p;
    }
    
    // Step 4: Store model
    Serial.printf("💾 Storing model at ID: %d\n", id);
    p = finger.storeModel(id);
    if (p == FINGERPRINT_OK) {
        Serial.println("✅ Stored successfully!");
        return FINGERPRINT_OK;
    } else {
        Serial.println("❌ Error storing model");
        return p;
    }
}

void deleteFingerprint(int id) {
    Serial.printf("🗑️  Deleting fingerprint ID: %d\n", id);
    
    uint8_t p = FINGERPRINT_PACKETRECIEVEERR;
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.deleteModel(id);
        xSemaphoreGive(sensorMutex);
    }
    
    if (p == FINGERPRINT_OK) {
        Serial.printf("✅ Deleted ID: %d\n", id);
    } else {
        Serial.printf("❌ Error deleting ID: %d\n", id);
    }
}

void listAllFingerprints() {
    Serial.println("📋 Listing all stored fingerprints...");
    
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        finger.getTemplateCount();
        xSemaphoreGive(sensorMutex);
    }
    Serial.printf("Total templates: %d\n", finger.templateCount);
    
    // Looping through all IDs is too slow for large capacity
    Serial.println("  (List suppressed for speed)");
}

void emptyDatabase() {
    Serial.println("⚠️  Emptying entire database...");
    
    uint8_t p = FINGERPRINT_PACKETRECIEVEERR;
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.emptyDatabase();
        xSemaphoreGive(sensorMutex);
    }
    
    if (p == FINGERPRINT_OK) {
        Serial.println("✅ Fingerprint database cleared!");
    } else {
        Serial.println("❌ Error clearing database");
    }
}

// ============================================================================
// USER MANAGEMENT FUNCTIONS
// ============================================================================

// User management now handled via API calls - no local storage

void playBuzzer(int duration) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(duration);
    digitalWrite(BUZZER_PIN, LOW);
}

// ============================================================================
// DATA LOGGING FUNCTIONS
// ============================================================================

// Background task queue - Using char arrays to prevent Heap/String crashes across cores
struct BackgroundTask {
    char type[32];
    char url[128];
    char payload[512]; // Increased size for safety
    char method[16];
    unsigned long timestamp;
};

BackgroundTask backgroundTasks[5];  // Queue for 5 tasks
volatile int taskCount = 0; 

 


void addBackgroundTask(const String& type, const String& url, const String& payload, const String& method) {
    if (taskMutex != NULL) {
        if (xSemaphoreTake(taskMutex, (TickType_t) 100) == pdTRUE) {
            if (taskCount >= 5) {
                Serial.printf("⚠️  Background task queue full (%d), skipping %s\n", taskCount, type.c_str());
                xSemaphoreGive(taskMutex);
                return;
            }
            
            // Safe copy to char arrays
            strlcpy(backgroundTasks[taskCount].type, type.c_str(), sizeof(backgroundTasks[taskCount].type));
            strlcpy(backgroundTasks[taskCount].url, url.c_str(), sizeof(backgroundTasks[taskCount].url));
            strlcpy(backgroundTasks[taskCount].payload, payload.c_str(), sizeof(backgroundTasks[taskCount].payload));
            strlcpy(backgroundTasks[taskCount].method, method.c_str(), sizeof(backgroundTasks[taskCount].method));
            backgroundTasks[taskCount].timestamp = millis();
            
            taskCount++;
            Serial.printf("📋 Added background task: %s (%d in queue)\n", type.c_str(), taskCount);
            xSemaphoreGive(taskMutex);
        } else {
             Serial.println("⚠️  Could not take mutex for addBackgroundTask");
        }
    } else {
        // Fallback for early boot
        if (taskCount < 5) {
             strlcpy(backgroundTasks[taskCount].type, type.c_str(), sizeof(backgroundTasks[taskCount].type));
             strlcpy(backgroundTasks[taskCount].url, url.c_str(), sizeof(backgroundTasks[taskCount].url));
             strlcpy(backgroundTasks[taskCount].payload, payload.c_str(), sizeof(backgroundTasks[taskCount].payload));
             strlcpy(backgroundTasks[taskCount].method, method.c_str(), sizeof(backgroundTasks[taskCount].method));
             backgroundTasks[taskCount].timestamp = millis();
             taskCount++;
        }
    }
}

// ============================================================================
// SYNC FUNCTIONS
// ============================================================================

void processBackgroundTasks(); // Forward declaration

// FreeRTOS Network Task
void networkTask(void * parameter) {
    Serial.print("🌐 Network Task running on Core: ");
    Serial.println(xPortGetCoreID());

    for(;;) {
        // Check for WiFi reconnection if needed
        if (WiFi.status() != WL_CONNECTED) {
             vTaskDelay(5000 / portTICK_PERIOD_MS);
             continue;
        }

        // Check queue safely
        bool hasTask = false;
        if (xSemaphoreTake(taskMutex, (TickType_t) 100) == pdTRUE) {
            if (taskCount > 0) {
                hasTask = true;
            }
            xSemaphoreGive(taskMutex);
        }

        if (hasTask) {
            processBackgroundTasks();
        } else {
            vTaskDelay(100 / portTICK_PERIOD_MS); // Sleep if no tasks
        }
        
        // Small yield
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
}

void syncUsers() {
    Serial.println("🔄 Sync disabled (Remote handles names)");
    // addBackgroundTask("SYNC_USERS_API", url, "", "GET"); 
}

void processBackgroundTasks() {
    BackgroundTask task;
    bool found = false;

    // CRITICAL SECTION: Pop task immediately
    if (xSemaphoreTake(taskMutex, (TickType_t) 1000) == pdTRUE) {
        if (taskCount > 0 && WiFi.status() == WL_CONNECTED) {
            task = backgroundTasks[0];
            
            // Shift queue immediately
            for (int i = 0; i < taskCount - 1; i++) {
                backgroundTasks[i] = backgroundTasks[i + 1];
            }
            taskCount--;
            found = true;
            Serial.printf("📋 Processing task: %s (Remaining: %d)\n", task.type, taskCount);
        }
        xSemaphoreGive(taskMutex);
    }
    
    if (!found) return;
    
    // ========================================================================
    // SPECIAL TASK HANDLERS (Non-Generic HTTP)
    // ========================================================================
    
    // 1. LINE Notification
    if (strcmp(task.type, "LINE_NOTIFY_LIB") == 0) {
        Serial.printf("📤 Sending LINE: %s\n", task.payload);
        
        WiFiClientSecure client;
        client.setInsecure(); 
        
        HTTPClient http;
        if (http.begin(client, "https://api.line.me/v2/bot/message/push")) {
            http.addHeader("Content-Type", "application/json");
            http.addHeader("Authorization", "Bearer " + String(LINE_TOKEN));
            http.setTimeout(15000); 
            
            // Build JSON payload
            DynamicJsonDocument doc(512);
            doc["to"] = LINE_DESTINATION_ID;
            JsonArray messages = doc.createNestedArray("messages");
            JsonObject msgObj = messages.createNestedObject();
            msgObj["type"] = "text";
            msgObj["text"] = task.payload; 
            
            String jsonPayload;
            serializeJson(doc, jsonPayload);
            
            int httpCode = http.POST(jsonPayload);
            if (httpCode == 200) {
                 Serial.println("✅ LINE notify successful");
            } else {
                 Serial.printf("❌ LINE notify fail (HTTP %d)\n", httpCode);
            }
            http.end();
        } else {
            Serial.println("❌ Could not connect to LINE API");
        }
        
    } else {
        // ========================================================================
        // GENERIC HTTP HANDLERS
        // ========================================================================
        HTTPClient http;
        http.begin(task.url);
        http.addHeader("Content-Type", "application/json");
        http.setTimeout(5000);  
        
        int httpCode = -1;
        String response = "";
        
        if (strcmp(task.method, "GET") == 0) {
            httpCode = http.GET();
            if (httpCode > 0) response = http.getString();
        } else if (strcmp(task.method, "POST") == 0) {
            httpCode = http.POST(task.payload);
            if (httpCode > 0) response = http.getString();
        }
        
        if (httpCode > 0) {
            // Process generic task types
            if (strcmp(task.type, "VERIFY_CLOUD") == 0) {
                Serial.printf("☁️  Cloud verify response: HTTP %d\n", httpCode);
                handleCloudVerifyResponse(response);
            } else if (strcmp(task.type, "ENROLL_CLOUD") == 0) {
                Serial.printf("☁️  Cloud enroll response: HTTP %d\n", httpCode);
                if (httpCode == 200) {
                    Serial.println("✅ Fingerprint enrolled to cloud successfully");
                } else {
                    Serial.printf("❌ Enrollment failed with HTTP %d\n", httpCode);
                }
            } else if (strcmp(task.type, "GOOGLE_SHEETS") == 0) {
                if (httpCode == 200 || httpCode == 302) {
                    Serial.printf("✅ Google Sheets logged successfully\n");
                } else {
                    Serial.printf("⚠️  Google Sheets HTTP %d\n", httpCode);
                }
            } else if (strcmp(task.type, "SYNC_USERS_API") == 0) {
                 Serial.println("ℹ️  Ignored SYNC_USERS_API task");
            }
        } else {
            Serial.printf("❌ Background %s failed: %s\n", task.type, http.errorToString(httpCode).c_str());
        }
        
        http.end();
    } // End Generic HTTP Handler logic (else from LINE check)
}

void sendToGoogleSheets(int fingerprintId, String userName, String status, int confidence) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("⚠️  WiFi not connected, skipping Google Sheets");
        return;
    }
    
    // ตรวจสอบว่ามี URL หรือไม่
    if (strlen(GOOGLE_SCRIPT_URL) == 0) {
        return;  // Silent skip if no URL
    }
    
    // Get current timestamp
    time_t now = time(nullptr);
    char timestamp[30];
    
    if (now < 8 * 3600 * 24) {  // Time not synced yet (before 1970-01-08)
        // Use millis() as relative timestamp
        unsigned long uptime = millis() / 1000;
        sprintf(timestamp, "BOOT+%02lu:%02lu:%02lu", 
                uptime / 3600, (uptime % 3600) / 60, uptime % 60);
    } else {
        // Use real timestamp
        struct tm timeinfo;
        localtime_r(&now, &timeinfo);
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &timeinfo);
    }
    
    // Create JSON payload matching Google Sheets headers
    String payload = "{";
    payload += "\"Timestamp\":\"" + String(timestamp) + "\",";
    payload += "\"FingerprintID\":" + String(fingerprintId) + ",";
    payload += "\"UserName\":\"" + userName + "\",";
    payload += "\"Status\":\"" + status + "\",";
    payload += "\"Confidence\":" + String(confidence) + ",";
    payload += "\"Device\":\"ESP32-Core\"";
    payload += "}";
    
    // Add to background queue instead of blocking
    addBackgroundTask("GOOGLE_SHEETS", GOOGLE_SCRIPT_URL, payload, "POST");
}

// Web Service function removed - only using Google Sheets now

// ============================================================================
// SERIAL COMMANDS
// ============================================================================

void handleSerialCommands() {
    if (Serial.available() > 0) {
        String command = Serial.readString();
        command.trim();
        command.toLowerCase();
        
        Serial.printf("📥 Command: %s\n", command.c_str());
        
        if (command == "verify" || command == "v") {
            verifyFingerprint();
        }
        else if (command == "enroll" || command == "e") {
            enrollFingerprint();
        }
        else if (command.startsWith("delete ") || command.startsWith("d ")) {
            int id = command.substring(command.indexOf(' ') + 1).toInt();
            if (id > 0 && id <= 127) {
                deleteFingerprint(id);
            } else {
                Serial.println("❌ Invalid ID (1-127)");
            }
        }
        else if (command == "list" || command == "l") {
            listAllFingerprints();
        }
        else if (command == "empty" || command == "clear") {
            Serial.println("⚠️  Are you sure? Type 'yes' to confirm:");
            delay(5000);
            if (Serial.available() > 0) {
                String confirm = Serial.readString();
                confirm.trim();
                confirm.toLowerCase();
                if (confirm == "yes") {
                    emptyDatabase();
                } else {
                    Serial.println("❌ Cancelled");
                }
            }
        }
        else if (command.startsWith("setid ")) {
            int id = command.substring(6).toInt();
            if (id > 0 && id <= 127) {
                enrollID = id;
                Serial.printf("✅ Next enroll ID set to: %d\n", enrollID);
            } else {
                Serial.println("❌ Invalid ID (1-127)");
            }
        }
        else if (command.startsWith("checkin ") || command.startsWith("ci ")) {
            Serial.println("⚠️  No user database - use Google Sheets");
        }
        else if (command.startsWith("checkout ") || command.startsWith("co ")) {
            Serial.println("⚠️  No user database - use Google Sheets");
        }
        else if (command == "users" || command == "u") {
            Serial.println("📋 No user database - check Google Sheets");
        }
        else if (command.startsWith("adduser ")) {
            Serial.println("⚠️  No user database - users added via enrollment");
        }
        else if (command == "mode") {
            Serial.println("📊 Current Mode:");
            if (currentMode == MODE_VERIFY) {
                Serial.println("  🔍 VERIFY");
            } else if (currentMode == MODE_ENROLL) {
                Serial.println("  📝 ENROLL");
            } else {
                Serial.println("  🗑️  DELETE");
            }
        }
        else if (command == "relaytest" || command == "rt") {
             Serial.println("🔓 TESTING RELAY...");
             unlockDoor();
        }
        else if (command == "help" || command == "?") {
            Serial.println("📋 Available Commands:");
            Serial.println("  verify, v          - ตรวจสอบลายนิ้วมือ");
            Serial.println("  enroll, e          - ลงทะเบียนลายนิ้วมือใหม่");
            Serial.println("  delete <id>, d     - ลบลายนิ้วมือ");
            Serial.println("  list, l            - แสดงรายการลายนิ้วมือทั้งหมด");
            Serial.println("  empty, clear       - ลบลายนิ้วมือทั้งหมด");
            Serial.println("  setid <id>         - ตั้ง ID สำหรับลงทะเบียน");
            Serial.println("  mode               - แสดงโหมดปัจจุบัน");
            Serial.println("  help, ?            - แสดงคำสั่งทั้งหมด");
            Serial.println("\n📊 Data Storage:");
            Serial.println("  All access logs → Google Sheets");
            Serial.println("  No local user database");
        }
        else {
            Serial.printf("❌ Unknown command: %s\n", command.c_str());
            Serial.println("💡 Type 'help' for available commands");
        }
    }
}

// ============================================================================
// ARDUINO SETUP & LOOP
// ============================================================================

void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("╔════════════════════════════════════════╗");
    Serial.println("║  ESP32 Fingerprint Scanner (AS608)     ║");
    Serial.println("╚════════════════════════════════════════╝");
    Serial.println();
    
    // Initialize WiFi first
    initWiFi();
    Serial.println();
    
    // Initialize LINE
    LINE.begin(LINE_TOKEN);
    
    // Initialize ESP-NOW
    Serial.println("📡 Initializing ESP-NOW...");
    initESPNow();
    Serial.println();
    
    Serial.println("🔍 Connecting to AS608 sensor...");
    Serial.printf("⚠️  Using GPIO: RX=%d, TX=%d\n", FINGER_RX, FINGER_TX);
    Serial.println("   AS608 TX (Yellow) → ESP32 RX (GPIO16)");
    Serial.println("   AS608 RX (White)  → ESP32 TX (GPIO17)");
    Serial.println("   AS608 VCC (Red)   → 5V");
    Serial.println("   AS608 GND (Black) → GND");
    Serial.println();
    
    // Try different baud rates
    int baudRates[] = {57600, 9600, 19200, 38400, 115200};
    bool sensorFound = false;
    int workingBaud = 0;
    
    for (int i = 0; i < 5; i++) {
        Serial.printf("📡 Trying baud rate: %d...\n", baudRates[i]);
        
        // Initialize serial with specific pins
        mySerial.begin(baudRates[i], SERIAL_8N1, FINGER_RX, FINGER_TX);
        delay(1000);  // Give more time for initialization
        
        // Try to verify password
        Serial.println("   Sending password verification...");
        if (finger.verifyPassword()) {
            Serial.printf("✅ AS608 sensor found at %d baud!\n", baudRates[i]);
            sensorFound = true;
            workingBaud = baudRates[i];
            break;
        } else {
            Serial.println("   ❌ No response");
        }
        
        mySerial.end();  // Close before trying next baud rate
        delay(100);
    }
    
    if (!sensorFound) {
        Serial.println();
        Serial.println("❌ AS608 sensor not found at any baud rate!");
        Serial.println("🔄 Restarting ESP32 in 5 seconds...");
        delay(5000);
        ESP.restart();
    }
    // Initialize Sensor 1
    finger.begin(57600);
    if (finger.verifyPassword()) {
        Serial.println("✅ Found fingerprint sensor 1!");
    } else {
        Serial.println("❌ Did not find fingerprint sensor 1 :(");
    }

    // Initialize Sensor 2
    mySerial2.begin(57600, SERIAL_8N1, FINGER2_RX, FINGER2_TX);
    finger2.begin(57600);
    if (finger2.verifyPassword()) {
        Serial.println("✅ Found fingerprint sensor 2!");
    } else {
        Serial.println("❌ Did not find fingerprint sensor 2 :(");
    }
    
    Serial.println("Reading sensor parameters");
    finger.getParameters();
    Serial.printf("Status: 0x%X\n", finger.status_reg);
    Serial.printf("Sys ID: 0x%X\n", finger.system_id);
    Serial.printf("Capacity: %d\n", finger.capacity);
    Serial.printf("Security level: %d\n", finger.security_level);
    Serial.printf("Device address: 0x%X\n", finger.device_addr);
    Serial.printf("Packet len: %d\n", finger.packet_len);
    Serial.printf("Baud rate: %d\n", finger.baud_rate);
    
    Serial.printf("  Templates Stored S1: %d\n", finger.templateCount);
    
    // Check S2 Count
    finger2.getTemplateCount();
    Serial.printf("  Templates Stored S2: %d\n\n", finger2.templateCount);
    
    // Optional: Clear fingerprint database (comment out if you want to keep existing fingerprints)
    // Uncomment the lines below ONLY if you want to clear all fingerprints
    /*
    Serial.println("⚠️  CLEARING FINGERPRINT DATABASE...");
    uint8_t clearResult = finger.emptyDatabase();
    if (clearResult == FINGERPRINT_OK) {
        Serial.println("✅ Fingerprint database cleared!");
        finger.getTemplateCount();
        Serial.printf("📊 Templates after clear: %d\n", finger.templateCount);
    }
    */
    
    // Initialize buzzer
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);

    // Initialize Relay (Active LOW with Weak Pull-Up)
    // INPUT_PULLUP = 3.3V (OFF) - Stronger than floating
    // OUTPUT LOW = GND (ON)
    digitalWrite(RELAY_PIN, HIGH); // Pre-set HIGH buffer
    pinMode(RELAY_PIN, INPUT_PULLUP); // Start OFF (3.3V)

    // Initialize Unlock Button
    pinMode(UNLOCK_BUTTON_PIN, INPUT_PULLUP);
    
    Serial.println("✅ Setup completed!");
    Serial.println("💡 Type 'help' for available commands");
    Serial.println("🔍 Current Mode: VERIFY (Local + Cloud Sync)");
    Serial.println("👆 Use Remote Control (PREV+NEXT 3sec) to enroll users");
    Serial.println("🔄 Local matching for accuracy + Cloud sync for backup");
    
    if (finger.templateCount > 0) {
        Serial.printf("📋 Found %d existing fingerprints - ready to use!\n", finger.templateCount);
    } else {
        Serial.println("📋 No fingerprints found - please enroll users first");
    }
    Serial.println();
    
    // Sync users at boot
    syncUsers();
    
    // Create Mutexes
    taskMutex = xSemaphoreCreateMutex();
    sensorMutex = xSemaphoreCreateMutex();
    
    // Start Network Task on Core 0
    xTaskCreatePinnedToCore(
        networkTask,        // Function
        "NetworkTask",      // Name
        10000,              // Stack size
        NULL,               // Parameters
        1,                  // Priority
        &networkTaskHandle, // Handle
        0                   // Core 0
    );

    // System Ready Beep
    playBuzzer(200);
}

// Daily Restart Logic
void checkDailyRestart() {
    struct tm timeInfo;
    if (getLocalTime(&timeInfo)) {
        if (timeInfo.tm_hour == 0 && timeInfo.tm_min == 0 && timeInfo.tm_sec <= 2) {
            Serial.println("🕛 Midnight - Auto Restarting...");
            delay(1000);
            ESP.restart();
        }
    }
}

void loop() {
    checkDailyRestart(); // Chech daily restart

    // Daily Sync at 03:00 AM
    static int lastSyncDay = -1;
    struct tm timeinfo;
    // Sync logic removed
    // if (getLocalTime(&timeinfo)) { ... }

    // Handle Manual Unlock Button
    if (digitalRead(UNLOCK_BUTTON_PIN) == LOW) {
        if (!relayActive) Serial.println("🔘 Button Pressed!"); 
        unlockDoor();
        // Wait for release to prevent timer extension loop
        delay(250); 
    }

    // Handle Relay Auto-Lock
    if (relayActive && (millis() - relayTimer > RELAY_DURATION)) {
        pinMode(RELAY_PIN, INPUT_PULLUP); // Float High = OFF
        relayActive = false;
        Serial.println("🔒 Door auto-locked");
    }

    // Handle incoming ESP-NOW data (moved from ISR)
    if (dataReceived) {
        dataReceived = false;
        handleCommand(incomingData.command);
    }

    // Handle serial commands
    handleSerialCommands();
    
    // Check for fingerprint ONLY in VERIFY mode
    if (currentMode == MODE_VERIFY && !isEnrolling) {
        // Check Sensor 1
        checkSensor(&finger, 1);
        // Check Sensor 2
        checkSensor(&finger2, 2);
    }
    else if (currentMode == MODE_ENROLL) {
        // In enroll mode, wait for command only
    }
    else if (currentMode == MODE_DELETE) {
        // In delete mode, wait for command only
    }
    
    // No HTTP polling - enrollment only via Remote control
    
    // Process background tasks (non-blocking)
    static unsigned long lastTaskProcess = 0;
    if (millis() - lastTaskProcess > 100) { // Process tasks ทุก 100ms (เร็วขึ้น)
        if (taskCount > 0) {
            processBackgroundTasks();
        }
        lastTaskProcess = millis();
    }
    
    // Check WiFi Status every 30 seconds
    if (millis() - lastWiFiCheck >= WIFI_CHECK_INTERVAL) {
        lastWiFiCheck = millis();
        checkWiFiStatus();
    }
    
    delay(50); // เพียงพอสำหรับการตอบสนอง
}


// ============================================================================
// HTTP CLIENT HELPER
// ============================================================================

// ============================================================================
// ENROLLMENT STATUS FUNCTIONS
// ============================================================================

void sendEnrollmentStatus(const char* command, int fpId, const char* message, int step) {
    // Clear any pending ESP-NOW messages first
    memset(&outgoingData, 0, sizeof(outgoingData)); // Clear all
    strcpy(outgoingData.command, command); // CRITICAL FIX: Copy command
    outgoingData.userId = fpId;
    strcpy(outgoingData.message, message);
    outgoingData.step = step;
    strcpy(outgoingData.userName, "Enrollment"); // generic name
    
    // Send redundant messages (3 times) to ensure receipt
    for (int i = 0; i < 3; i++) {
        esp_err_t result = esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        if (result == ESP_OK) {
            Serial.printf("📤 ✅ Sent (%d/3): %s - %s\n", i+1, command, message);
        } else {
             Serial.printf("📤 ❌ Failed (%d/3): %s\n", i+1, command);
        }
        delay(20); // Small interval between redundant packets
    }
    
    delay(2000); // Give much more time for Remote to process and display
    
    // Force ESP-NOW transmission by yielding to system
    yield();
    delay(100);
    yield();
}

uint8_t getFingerprintEnrollWithStatus(int id) {
    int p = -1;
    
    // Step 1: Get first image
    // sendEnrollmentStatus("ENROLL_STEP", id, "Place finger 1", 1); // REMOVED for audio-only flow
    
    // Audio Cue: 1 Beep = Place Finger 1
    playBuzzer(200);
    Serial.println("🔊 Buzzer: 1 beep (Place finger 1)");
    
    Serial.println("👆 Place finger #1...");
    
    // Wait for finger placement with timeout
    unsigned long startTime = millis();
    while (p != FINGERPRINT_OK && !enrollmentCancelled && (millis() - startTime < 30000)) {
        processBackgroundTasks(); // Check for cancel commands
        
        if (xSemaphoreTake(sensorMutex, (TickType_t) 100) == pdTRUE) {
            p = finger.getImage();
            xSemaphoreGive(sensorMutex);
        } else {
             // Failed to take mutex, treat as no finger or retry
             p = FINGERPRINT_NOFINGER;
        }
        switch (p) {
            case FINGERPRINT_OK:
                Serial.println("📸 Image #1 captured");
                // Buzzer 1 beep for first finger placement -> MOVED TO START
                break;
            case FINGERPRINT_NOFINGER:
                delay(200);
                break;
            default:
                Serial.println("❌ Error capturing image #1");
                sendEnrollmentStatus("ENROLL_ERROR", id, "Image 1 error", 0);
                return p;
        }
    }
    
    // Check timeout
    if (millis() - startTime >= 30000) {
        Serial.println("⏱️  Enrollment timeout - no finger detected");
        sendEnrollmentStatus("ENROLL_ERROR", id, "Timeout", 0);
        return 255;
    }
    
    // Check if cancelled
    if (enrollmentCancelled) {
        Serial.println("❌ Enrollment cancelled during step 1");
        return 255; // Custom error code for cancelled
    }
    
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.image2Tz(1);
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_PACKETRECIEVEERR; // Mutex fail
    }
    if (p != FINGERPRINT_OK) {
        Serial.println("❌ Error converting image #1");
        sendEnrollmentStatus("ENROLL_ERROR", id, "Convert error", 0);
        return p;
    }
    
    // Audio Cue: 2 Beeps = Lift Finger
    playBuzzer(200);
    delay(100);
    playBuzzer(200);
    Serial.println("🔊 Buzzer: 2 beeps (Lift finger)");
    
    Serial.println("✋ Remove finger");
    
    // sendEnrollmentStatus("ENROLL_STEP", id, "Remove finger", 2); // REMOVED for audio-only flow
    delay(2000); // Give time for user to lift finger
    
    // Wait for finger removal with cancel check
    unsigned long waitStart = millis();
    p = 0;
    while (p != FINGERPRINT_NOFINGER && !enrollmentCancelled && millis() - waitStart < 10000) {
        processBackgroundTasks(); // Check for cancel
        if (xSemaphoreTake(sensorMutex, (TickType_t) 100) == pdTRUE) {
            p = finger.getImage();
            xSemaphoreGive(sensorMutex);
        }

        delay(200);
    }
    
    if (enrollmentCancelled) {
        Serial.println("❌ Enrollment cancelled during finger removal");
        return 255;
    }
    
    // Step 2: Get second image
    // sendEnrollmentStatus("ENROLL_STEP", id, "Place finger 2", 2); // REMOVED for audio-only flow
    
    // Audio Cue: 1 Beep = Place Finger 2
    playBuzzer(200);
    Serial.println("🔊 Buzzer: 1 beep (Place finger 2)");
    
    Serial.println("👆 Place same finger again...");
    delay(2000); // Give time for user to place finger
    
    // Wait for second finger placement with timeout
    startTime = millis();
    p = -1;
    while (p != FINGERPRINT_OK && !enrollmentCancelled && (millis() - startTime < 30000)) {
        processBackgroundTasks(); // Check for cancel commands
        
        if (xSemaphoreTake(sensorMutex, (TickType_t) 100) == pdTRUE) {
            p = finger.getImage();
            xSemaphoreGive(sensorMutex);
        } else {
            p = FINGERPRINT_NOFINGER;
        }
        switch (p) {
            case FINGERPRINT_OK:
                Serial.println("📸 Image #2 captured");
                break;
            case FINGERPRINT_NOFINGER:
                delay(200);
                break;
            default:
                Serial.println("❌ Error capturing image #2");
                sendEnrollmentStatus("ENROLL_ERROR", id, "Image 2 error", 0);
                return p;
        }
    }
    
    // Check timeout
    if (millis() - startTime >= 30000) {
        Serial.println("⏱️  Enrollment timeout - no second finger detected");
        sendEnrollmentStatus("ENROLL_ERROR", id, "Timeout", 0);
        return 255;
    }
    
    // Check if cancelled
    if (enrollmentCancelled) {
        Serial.println("❌ Enrollment cancelled during step 2");
        return 255; // Custom error code for cancelled
    }
    
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.image2Tz(2);
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_PACKETRECIEVEERR;
    }
    if (p != FINGERPRINT_OK) {
        Serial.println("❌ Error converting image #2");
        sendEnrollmentStatus("ENROLL_ERROR", id, "Convert error", 0);
        return p;
    }
    
    // Step 3: Create model
    // sendEnrollmentStatus("ENROLL_STEP", id, "Creating model", 3); // REMOVED for audio-only flow
    Serial.println("🔄 Creating model...");
    
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.createModel();
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_PACKETRECIEVEERR;
    }
    if (p != FINGERPRINT_OK) {
        if (p == FINGERPRINT_ENROLLMISMATCH) {
            Serial.println("❌ Fingerprints don't match - try again");
            sendEnrollmentStatus("ENROLL_ERROR", id, "No match", 0);
        } else {
            Serial.printf("❌ Error creating model (Error: %d)\n", p);
            sendEnrollmentStatus("ENROLL_ERROR", id, "Model failed", 0);
        }
        return p;
    }
    


    // Step 4: Store locally AND verify
    Serial.println("💾 Storing fingerprint locally...");
    
    // Store locally
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = finger.storeModel(id);
        xSemaphoreGive(sensorMutex);
    } else {
        p = FINGERPRINT_PACKETRECIEVEERR;
    }

    if (p == FINGERPRINT_OK) {
        Serial.printf("✅ Fingerprint stored locally at ID: %d\n", id);
        
        // IMMEDIATE VERIFICATION
        Serial.println("🔍 Verifying enrollment data...");
        // Delay slightly for sensor to stabilize?
        delay(100);
        
        if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
             p = finger.fingerFastSearch();
             xSemaphoreGive(sensorMutex);
        }
        
        if (p == FINGERPRINT_OK) {
             Serial.printf("✅ Verified! Found ID: %d, Confidence: %d\n", finger.fingerID, finger.confidence);
             Serial.println("☁️  Verified - Ready!");
             delay(500); 
             return FINGERPRINT_OK;
        } else {
             Serial.printf("❌ Verification failed after store! Error: %d\n", p);
             sendEnrollmentStatus("ENROLL_ERROR", id, "Verify Failed", 0);
             return p; 
        }
    } else {
        Serial.printf("❌ Error storing locally (Error: %d)\n", p);
        sendEnrollmentStatus("ENROLL_ERROR", id, "Store failed", 0);
        return p;
    }
}

// ============================================================================
// HTTP POLLING FUNCTIONS
// ============================================================================

// Cloud-based fingerprint functions
// Local + Cloud fingerprint verification
// Cloud-based fingerprint functions
// Local + Cloud fingerprint verification
String extractFingerprintTemplate(Adafruit_Fingerprint* fp) {
    Serial.println("🔍 Local + Cloud mode: Using local matching for accuracy...");
    
    // Use local fingerprint matching for maximum accuracy
    uint8_t p = FINGERPRINT_PACKETRECIEVEERR;
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        p = fp->fingerFastSearch();
        xSemaphoreGive(sensorMutex);
    }

    
    if (p == FINGERPRINT_OK) {
        // Found in local database - this is AUTHORIZED
        int matchedID = fp->fingerID;
        int matchedConfidence = fp->confidence;
        
        Serial.printf("✅ LOCAL MATCH FOUND! ID: %d, Confidence: %d%%\n", matchedID, matchedConfidence);
        
        // Verify confidence threshold (should be > 30%)
        if (matchedConfidence > 30) {
            Serial.printf("🔓 ACCESS GRANTED - Confidence %d%% > 30%% threshold\n", matchedConfidence);
            
            // Create template for cloud sync
            String fpTemplate = "LOCAL_MATCH_ID" + String(matchedID);
            fpTemplate += "_CONF" + String(matchedConfidence);
            fpTemplate += "_TIME" + String(millis());
            
            // Add device signature for uniqueness
            if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
                fp->getParameters();
                xSemaphoreGive(sensorMutex);
            }
            fpTemplate += "_SYS" + String(fp->system_id, HEX);
            
            Serial.printf("📤 Cloud sync template: %s\n", fpTemplate.c_str());
            return fpTemplate;
        } else {
            Serial.printf("❌ LOW CONFIDENCE: %d%% < 30%% threshold\n", matchedConfidence);
            Serial.println("🔒 ACCESS DENIED - Confidence too low");
            
            // Send ACCESS DENIED to Remote LCD
            strcpy(outgoingData.command, "ACCESS_DENIED");
            outgoingData.userId = -1;
            strcpy(outgoingData.userName, "Unknown");
            strcpy(outgoingData.message, "Low Confidence");
            outgoingData.step = matchedConfidence;
            esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
            
            return "";
        }
        
    } else if (p == FINGERPRINT_NOTFOUND) {
        // NOT found in local database - UNAUTHORIZED
        Serial.println("❌ FINGERPRINT NOT ENROLLED in local database");
        Serial.println("🔒 ACCESS DENIED - This fingerprint is not registered");
        
        // Send ACCESS DENIED to Remote LCD
        strcpy(outgoingData.command, "ACCESS_DENIED");
        outgoingData.userId = -1;
        strcpy(outgoingData.userName, "Unknown");
        strcpy(outgoingData.message, "Not Enrolled");
        outgoingData.step = 0;
        esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        
        return "";
    } else {
        // Search error
        Serial.printf("❌ FINGERPRINT SEARCH ERROR: %d\n", p);
        Serial.println("🔒 ACCESS DENIED - Scan error");
        
        // Send ACCESS DENIED to Remote LCD
        strcpy(outgoingData.command, "ACCESS_DENIED");
        outgoingData.userId = -1;
        strcpy(outgoingData.userName, "Unknown");
        strcpy(outgoingData.message, "Scan Error");
        outgoingData.step = 0;
        esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
        
        return "";
    }
}



// Template creation for enrollment (different from verification)
String getTemplateFromSensor() {
    Serial.println("📋 Creating enrollment template...");
    
    // For enrollment, create a unique template based on the stored model
    // This is different from verification which searches the database
    
    // Create enrollment-specific template
    String enrollTemplate = "ENROLL_TEMPLATE_" + String(random(1000, 9999), HEX);
    
    // Add system info for uniqueness
    // Add system info for uniqueness
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        finger.getParameters();
        xSemaphoreGive(sensorMutex);
    }
    enrollTemplate += "_SYS" + String(finger.system_id, HEX);
    enrollTemplate += "_TIME" + String(millis());
    
    Serial.printf("✅ Enrollment template created: %s\n", enrollTemplate.c_str());
    return enrollTemplate;
}

void handleCloudVerifyResponse(String response) {
    Serial.printf("📥 Cloud response: %s\n", response.c_str());
    
    if (response.length() > 0) {
        DynamicJsonDocument doc(1024);
        DeserializationError error = deserializeJson(doc, response);
        
        if (error) {
            Serial.printf("⚠️  Cloud JSON parse error: %s\n", error.c_str());
            
            // Fallback logging for parse errors (e.g. Cloudflare HTML response)
            int localID = finger.fingerID;
            int localConf = finger.confidence;
            String localName = "User-" + String(localID);
            
            if (strlen(GOOGLE_SCRIPT_URL) > 0) {
                // Default to ACCESS granted because local match was successful
                sendToGoogleSheets(localID, localName, "ACCESS", localConf);
                Serial.printf("📊 Google Sheets logged: ACCESS (Cloud error: %s)\n", error.c_str());
            }
            return;
        }
        
        if (doc["success"]) {
            if (doc["match"]) {
                // Cloud found match - get Check-in/Check-out info
                int fpId = doc["fingerprint"]["fingerprintId"];
                String name = doc["fingerprint"]["name"];
                int confidence = doc["fingerprint"]["confidence"];
                String action = doc["fingerprint"]["action"] | "ACCESS";
                String status = doc["fingerprint"]["status"] | "UNKNOWN";
                
                Serial.printf("✅ Cloud match: ID %d, Name: %s\n", fpId, name.c_str());
                Serial.printf("🔄 Action: %s, Status: %s\n", action.c_str(), status.c_str());
                
                // Now log to Google Sheets with proper Check-in/Check-out action
                if (strlen(GOOGLE_SCRIPT_URL) > 0) {
                    sendToGoogleSheets(fpId, name, action, confidence);
                    Serial.printf("📊 Google Sheets logged: %s\n", action.c_str());
                }

                // Send Updated Status to Remote LCD
                memset(&outgoingData, 0, sizeof(outgoingData));
                strcpy(outgoingData.command, "ACCESS_GRANTED");
                outgoingData.userId = fpId;
                strcpy(outgoingData.userName, name.c_str());
                
                // Use action (Check-in/Check-out) as message
                // Limit to 20 chars to fit LCD
                String displayMsg = action; 
                if (displayMsg.length() > 20) displayMsg = displayMsg.substring(0, 20);
                strcpy(outgoingData.message, displayMsg.c_str());
                
                outgoingData.step = confidence;
                esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
                Serial.printf("📤 Sent to Remote: %s\n", displayMsg.c_str());
                
            } else {
                // Cloud didn't find match but local did - use fallback logging
                Serial.println("📊 Cloud: No match found");
                Serial.println("📋 Using fallback Google Sheets logging");
                
                // Get local match info for fallback logging
                int localID = finger.fingerID;
                int localConf = finger.confidence;
                String localName = "User-" + String(localID);
                
                if (strlen(GOOGLE_SCRIPT_URL) > 0) {
                    sendToGoogleSheets(localID, localName, "ACCESS", localConf);
                    Serial.println("📊 Google Sheets logged: ACCESS (fallback)");
                }
            }
        } else {
            String errorMsg = doc["error"] | "Unknown error";
            Serial.printf("📊 Cloud error: %s\n", errorMsg.c_str());
            
            // Fallback logging for cloud errors
            int localID = finger.fingerID;
            int localConf = finger.confidence;
            String localName = "User-" + String(localID);
            
            if (strlen(GOOGLE_SCRIPT_URL) > 0) {
                sendToGoogleSheets(localID, localName, "ACCESS", localConf);
                Serial.println("📊 Google Sheets logged: ACCESS (error fallback)");
            }
        }
    } else {
        Serial.println("📊 Empty cloud response - using fallback logging");
        
        // Fallback logging for empty response
        int localID = finger.fingerID;
        int localConf = finger.confidence;
        String localName = "User-" + String(localID);
        
        if (strlen(GOOGLE_SCRIPT_URL) > 0) {
            sendToGoogleSheets(localID, localName, "ACCESS", localConf);
            Serial.println("📊 Google Sheets logged: ACCESS (empty response fallback)");
        }
    }
}

// HTTP polling removed - enrollment only via Remote control

void processHttpResponse(String response) {
    if (response.length() > 0) {
        DynamicJsonDocument doc(1024);
        deserializeJson(doc, response);
        
        if (doc["success"] && doc["commands"].is<JsonArray>()) {
            JsonArray commands = doc["commands"];
            
            if (commands.size() > 0) {
                Serial.printf("📥 Found %d commands\n", commands.size());
                
                for (JsonObject command : commands) {
                    String type = command["type"];
                    
                    if (type == "enrollment-cancel") {
                        Serial.println("❌ Received cancel command");
                        enrollmentCancelled = true;
                        isEnrolling = false;
                        currentMode = MODE_VERIFY;
                        
                        // Send cancel status to Remote
                        sendEnrollmentStatus("ENROLL_CANCELLED", 0, "ยกเลิกการลงทะเบียน", 0);
                        Serial.println("🔍 Back to VERIFY mode");
                    }
                    else if (type == "fingerprint-enroll") {
                        int fingerprintId = command["fingerprintId"];
                        String userName = command["userName"];
                        
                        Serial.printf(" Processiing enrollment command: ID=%d, Name=%s\n", fingerprintId, userName.c_str());
                        Serial.println("🔄 Switching to ENROLL mode");
                        handleRemoteEnrollment(fingerprintId, userName);
                    }
                }
            }
        }
    }
}



// ENROLLMENT HANDLER
void handleRemoteEnrollment(int fingerprintId, String userName) {
    Serial.printf("📝 Starting enrollment for ID: %d, Name: %s\n", fingerprintId, userName.c_str());
    
    // Set enrollment state
    isEnrolling = true;
    enrollmentCancelled = false;
    currentMode = MODE_ENROLL;
    
    // Send start status to Remote via ESP-NOW
    sendEnrollmentStatus("ENROLL_START", fingerprintId, "Processing...", 0);
    
    Serial.printf("🗑️  Clearing slot %d to prevent conflicts...\n", fingerprintId);
    if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
        finger.deleteModel(fingerprintId);
        finger2.deleteModel(fingerprintId);
        xSemaphoreGive(sensorMutex);
    }
    
    // Step 1: Enroll on Sensor 1
    Serial.println("👉 Enroll on Sensor 1");
    // sendEnrollmentStatus("ENROLL_STEP", fingerprintId, "Scan Sensor 1", 1);
    
    uint8_t result = getFingerprintEnrollWithStatus(fingerprintId);
    
    if (result == FINGERPRINT_OK) {
        Serial.printf("✅ Enrollment success: ID %d\n", fingerprintId);
        
        // Verify Sensor 1 storage
        uint8_t verifyResult = FINGERPRINT_PACKETRECIEVEERR;
        if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
            verifyResult = finger.loadModel(fingerprintId); // Load to Buffer 1
            xSemaphoreGive(sensorMutex);
        }

        if (verifyResult == FINGERPRINT_OK) {
            Serial.printf("✅ Verified: Fingerprint stored at correct slot %d\n", fingerprintId);

            // ===========================================
            // CUSTOM SYNC TO SENSOR 2
            // ===========================================
            Serial.println("🔄 Syncing model to Sensor 2...");
            
            // Note: 'loadModel' above loaded template from Flash to Buffer 1 of Sensor 1
            
            bool syncSuccess = false;
            
            if (xSemaphoreTake(sensorMutex, (TickType_t) 5000) == pdTRUE) {
                 // Call Custom Copy Function (Pass Serial References)
                 // finger -> mySerial2(Sensor 1 in code? No, mySerial is Sensor 1)
                 syncSuccess = copyModel(mySerial, mySerial2); 
                 xSemaphoreGive(sensorMutex);
            }
            
            if (syncSuccess) {
                 Serial.println("✅ Data transferred to Sensor 2 Buffer 1");
                 Serial.println("💾 Saving to Sensor 2 Flash...");
                 
                 uint8_t storeRes = FINGERPRINT_PACKETRECIEVEERR;
                 if (xSemaphoreTake(sensorMutex, (TickType_t) 1000) == pdTRUE) {
                      storeRes = finger2.storeModel(fingerprintId);
                      xSemaphoreGive(sensorMutex);
                 }
                 
                 if (storeRes == FINGERPRINT_OK) {
                      Serial.println("✅ Sync Complete: Copied to Sensor 2");
                 } else {
                      Serial.printf("❌ Sync Failed: Store error %d\n", storeRes);
                 }
            } else {
                 Serial.println("❌ Sync Failed: Data transfer error");
            }
            // ===========================================

        } else {
            Serial.printf("⚠️  Warning: Could not verify storage at slot %d\n", fingerprintId);
        }
        
        // Get fingerprint template
        String fpTemplate = getTemplateFromSensor();
        
        if (fpTemplate.length() > 0) {
            String enrollData = "{\"fingerprintId\":" + String(fingerprintId) + 
                               ",\"name\":\"" + userName + "\"" +
                               ",\"template\":\"" + fpTemplate + "\"}";
            addBackgroundTask("ENROLL_CLOUD", "https://shimon.kritsa0.xyz/api/fingerprints", enrollData, "POST");
        }
        
        sendEnrollmentStatus("ENROLL_SUCCESS", fingerprintId, "Saved!", 4);
        
        for (int i = 0; i < 3; i++) {
            playBuzzer(150);
            delay(100);
        }
        
    } else {
        Serial.printf("❌ Enrollment failed: ID %d, Error: %d\n", fingerprintId, result);
        sendEnrollmentStatus("ENROLL_FAILED", fingerprintId, "Error!", 0);
        playBuzzer(1000);
    }
    
    isEnrolling = false;
    currentMode = MODE_VERIFY;
    lastEnrollmentFinishTime = millis(); 
    Serial.println("🔍 Back to VERIFY mode");
}

String httpRequest(String method, String url, String payload) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("⚠️  WiFi not connected");
        return "";
    }
    
    HTTPClient http;
    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    
    int httpCode = -1;
    
    if (method == "GET") {
        httpCode = http.GET();
    } else if (method == "POST") {
        httpCode = http.POST(payload);
    } else if (method == "PUT") {
        httpCode = http.PUT(payload);
    } else if (method == "DELETE") {
        httpCode = http.sendRequest("DELETE");
    }
    
    String response = "";
    if (httpCode > 0) {
        response = http.getString();
        Serial.printf("📡 %s %s -> %d\n", method.c_str(), url.c_str(), httpCode);
    } else {
        Serial.printf("❌ HTTP %s error: %s\n", method.c_str(), http.errorToString(httpCode).c_str());
    }
    
    http.end();
    return response;
}

// Unlock Door Function
void unlockDoor() {
    if (!relayActive) {
        pinMode(RELAY_PIN, OUTPUT); // Switch to Output
        digitalWrite(RELAY_PIN, LOW); // Drive LOW (GND) -> ON
        relayActive = true;
        relayTimer = millis();
        playBuzzer(100);
        Serial.println("🔓 Door Unlocked (Relay Triggered)");
    } else {
        // Extend timer if already unlocked
        relayTimer = millis();
    }
}

// Check Sensor Function
void checkSensor(Adafruit_Fingerprint* fp, int id) {
    static unsigned long lastScanTime1 = 0;
    static unsigned long lastScanTime2 = 0;
    static int consecutiveDetections1 = 0;
    static int consecutiveDetections2 = 0;
    static bool waitingForRemoval1 = false;
    static bool waitingForRemoval2 = false;
    
    // Select state variables based on ID
    unsigned long* lastScanTime = (id == 1) ? &lastScanTime1 : &lastScanTime2;
    int* consecutiveDetections = (id == 1) ? &consecutiveDetections1 : &consecutiveDetections2;
    bool* waitingForRemoval = (id == 1) ? &waitingForRemoval1 : &waitingForRemoval2;

    if (millis() - *lastScanTime > 50) {
        uint8_t result = FINGERPRINT_NOFINGER;
        
        // Protect Sensor Access
        if (xSemaphoreTake(sensorMutex, (TickType_t) 100) == pdTRUE) {
            result = fp->getImage();
            xSemaphoreGive(sensorMutex);
        }

        if (!(*waitingForRemoval) && result == FINGERPRINT_OK) {
            (*consecutiveDetections)++;
            
            if (*consecutiveDetections >= 2) {
                Serial.printf("👆 Finger detected on Sensor %d\n", id);
                
                uint8_t p = FINGERPRINT_PACKETRECIEVEERR;
                if (xSemaphoreTake(sensorMutex, (TickType_t) 500) == pdTRUE) {
                    p = fp->image2Tz();
                    xSemaphoreGive(sensorMutex);
                }
                
                if (p == FINGERPRINT_OK) {
                    // Forward declaration issue? Ensure extractFingerprintTemplate is prototyped correctly
                    // We already updated the prototype and impl to take (Adafruit_Fingerprint* fp)
                    String fpTemplate = extractFingerprintTemplate(fp);
                    
                    if (fpTemplate.length() > 0) {
                        Serial.println("✅ Template extracted");
                        Serial.println("🔓 ACCESS GRANTED");
                        
                        int matchedID = fp->fingerID;
                        int confidence = fp->confidence; 
                        
                        // Default generic name - Remote will resolve actual name
                        String userName = "User-" + String(matchedID);
                        
                        // Legacy check removed - Trust Sensor
                        // if (matchedID > 0 && matchedID < 128 && users[matchedID].isValid) {
                        //     userName = String(users[matchedID].name);
                        //     Serial.printf("👤 Identified: %s (ID %d)\n", userName.c_str(), matchedID);
                        // }
                        
                        Serial.printf("👤 Identified: %s (ID %d)\n", userName.c_str(), matchedID);
                        
                        strcpy(outgoingData.command, "ACCESS_GRANTED");
                        outgoingData.userId = matchedID;
                        strcpy(outgoingData.userName, userName.c_str());
                        strcpy(outgoingData.message, "Access Granted");
                        outgoingData.step = confidence;
                        esp_now_send(remoteMac, (uint8_t*)&outgoingData, sizeof(outgoingData));
                        
                        String verifyData = "{\"template\":\"" + fpTemplate + "\"}";
                        addBackgroundTask("VERIFY_CLOUD", "https://shimon.kritsa0.xyz/api/fingerprints/verify", verifyData, "POST");
                        
                        unlockDoor();
                        
                        // AUDIO: Success (Long Beep)
                        playBuzzer(1000);
                    } else {
                         // Match failed (Template extraction returned empty)
                         Serial.println("❌ Match failed (Template empty)");
                         
                         // AUDIO: Fail (Double Short Beep)
                         playBuzzer(100);
                         delay(150);
                         playBuzzer(100);
                    }
                } else {
                    // Match failed (High confidence false positive or error)
                    Serial.println("❌ Match failed or low confidence"); 
                    // AUDIO: Fail (Double Short Beep)
                    playBuzzer(100);
                    delay(150);
                    playBuzzer(100);
                }
                
                *waitingForRemoval = true;
                *consecutiveDetections = 0;
                Serial.println("⏳ Waiting for finger removal...");
            }
        } else if (result == FINGERPRINT_NOFINGER) {
            if (*waitingForRemoval) {
                *waitingForRemoval = false;
                Serial.printf("✅ Ready for next scan (S%d)\n", id);
            }
            *consecutiveDetections = 0;
        }
        
        *lastScanTime = millis();
    }
}
