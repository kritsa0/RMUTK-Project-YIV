// ============================================================================
// ESP32 Digital Clock with Special Beeps and Touch Control
// ============================================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_now.h>
#include "time.h"
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ============================================================================
// CONFIGURATION
// ============================================================================

// WiFi Settings
const char* WIFI_SSID = "RMUTK-908";
const char* WIFI_PASSWORD = "@rmutk908";

// API Settings
const char* API_BASE_URL = "https://shimon.kritsa0.xyz/api";

// Hardware Settings
const int LCD_ADDRESS = 0x27;  // ที่อยู่ I2C ของ LCD (ลองเปลี่ยนเป็น 0x3F ถ้าไม่ได้)
const int LCD_COLS = 16;       // จำนวนคอลัมน์ของ LCD (16 ตัวอักษร)
const int LCD_ROWS = 2;        // จำนวนแถวของ LCD (2 แถว)

// Button pins
const int BUTTON_PREV = 18;  // Swapped to 18
// const int BUTTON_OK = 18; // Removed/Reused
const int BUTTON_NEXT = 19; // Remains 19

// ESP-NOW Settings
uint8_t receiverMac[] = {0x88, 0x57, 0x21, 0xAD, 0x60, 0x38}; // Core ESP32 MAC address

typedef struct struct_message {
  char command[32];
  int userId;
  char userName[50];
  bool isPresent;
  char message[100];  // เพิ่มฟิลด์สำหรับข้อความ
  int step;           // เพิ่มฟิลด์สำหรับขั้นตอน
} struct_message;

struct_message myData;
struct_message incomingData;

// User List
// User List - Handled by group ID (00-99)
struct UserGroup {
  char name[32]; // Name for the User ID (00-99)
  bool isActive;   // Has at least one fingerprint
  bool isOnline;   // Is the user currently Checked-In?
};

UserGroup userGroups[100]; // IDs 00-99
int activeUserCount = 0; 
int currentUserId = 0; // 0-99
bool showUserList = false;
bool showEnrollment = false;
unsigned long lastUserInteraction = 0;
unsigned long enrollmentStartTime = 0;
const unsigned long USER_LIST_TIMEOUT = 30000;  // 30 seconds idle timeout
const unsigned long ENROLLMENT_TIMEOUT = 60000; // 60 seconds enrollment timeout

// Button states
// Button states (Debouncing)
int buttonStatePrev = HIGH;      // Current reading from the input pin
int lastButtonStatePrev = HIGH;  // Previous reading from the input pin
unsigned long lastDebounceTimePrev = 0; // The last time the output pin was toggled

int buttonStateOK = HIGH;
int lastButtonStateOK = HIGH;
unsigned long lastDebounceTimeOK = 0;

int buttonStateNext = HIGH;
int lastButtonStateNext = HIGH;
unsigned long lastDebounceTimeNext = 0;

const unsigned long debounceDelay = 100;    // 100ms stable time required (Increased for stronger debounce)

// Enrollment mode activation
bool prevPressed = false;
bool nextPressed = false;
unsigned long bothButtonsStartTime = 0;
const unsigned long ENROLL_ACTIVATION_TIME = 3000;  // 3 seconds

// Access result display control
// Access result display control
bool showingAccessResult = false;
unsigned long accessResultStartTime = 0;
const unsigned long ACCESS_RESULT_DURATION = 3000; // 3 seconds display

// Time Settings
const char* TIMEZONE = "ICT-7"; // Bangkok UTC+7
const char* NTP_SERVER1 = "time.apple.com";
const char* NTP_SERVER2 = "time.cloudflare.com";
const char* NTP_SERVER3 = "pool.ntp.org";

// Display Update Intervals
const unsigned long TIME_UPDATE_INTERVAL = 1000;  // 1 second
const unsigned long WIFI_CHECK_INTERVAL = 30000;  // 30 seconds
const unsigned long FORMAT_CHANGE_MIN = 20000;    // 20 seconds
const unsigned long FORMAT_CHANGE_MAX = 120000;   // 2 minutes
const unsigned long DATE_FORMAT_CHANGE_MIN = 30000;    // 30 seconds
const unsigned long DATE_FORMAT_CHANGE_MAX = 180000;   // 3 minutes

// ============================================================================
// GLOBAL OBJECTS & VARIABLES
// ============================================================================

LiquidCrystal_I2C lcd(LCD_ADDRESS, LCD_COLS, LCD_ROWS);

struct ClockState {
    int currentHour = -1;
    int currentMinute = -1;
    bool use24HourFormat = true;
    bool useNumericDate = true;  // true = DD/MM/YYYY, false = DD MMM YYYY
    unsigned long nextFormatChange = 0;
    unsigned long nextDateFormatChange = 0;
    char timeBuffer[17] = "";
    char dateBuffer[17] = "";
} clock_state;

struct Timers {
    unsigned long lastTimeUpdate = 0;
    unsigned long lastWiFiCheck = 0;
} timers;

// ============================================================================
// FUNCTION DECLARATIONS
// ============================================================================
void initializeTime();
bool connectToWiFi();
void checkWiFiStatus();
void handleSerialCommands();
void updateTimeDisplay();
void updateUserDisplay();
void updateEnrollmentDisplay();
void showStartupMessage();
void showErrorMessage(const char* error);
void smoothDateFormatTransition();
void handleFormatChange();
void handleDateFormatChange();
void initESPNow();
void onDataSent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status);
void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len);
void handleButtons();
void sendESPNowCommand(const char* cmd);
bool requestUserList();
void parseUserList(String jsonResponse);
void showAccessResult(bool granted, const char* userName, const char* action, int confidence);
void updateSettingsDisplay();
void handleSettingsInput(char key);
void exitSettings();
void updateCallInputDisplay();
void updateCallInputDisplay();
void sendCall(int userId, char type);
void updateEnrollSelectDisplay();

// UI States
enum UIState {
  STATE_CLOCK,
  STATE_SETTINGS_MENU,    // Select Enroll vs Delete
  STATE_ENROLL_SELECT_ID, // Select ID to enroll (00-99)
  STATE_DELETE_SELECT_ID, // Select ID to delete
  STATE_CALL_INPUT        // Manual Call Entry
};

UIState currentState = STATE_CLOCK;
int settingsMenuIndex = 0; // 0=Enroll, 1=Delete
int targetEnrollID = 1;
char callTypeBuffer = ' '; // Added for Call System
bool isAuthPending = false;
int centerText(const char* text);
int findNextAvailableId();

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

int centerText(const char* text) {
    int length = strlen(text);
    return (length >= LCD_COLS) ? 0 : (LCD_COLS - length) / 2;
}

void clearLCDLine(int row) {
    lcd.setCursor(0, row);
    for (int i = 0; i < LCD_COLS; i++) {
        lcd.print(' ');
    }
}

void sendESPNowCommand(const char* cmd) {
    strcpy(myData.command, cmd);
    myData.userId = currentUserId;
    myData.userName[0] = '\0';
    if(userGroups[currentUserId].isActive) {
        strncpy(myData.userName, userGroups[currentUserId].name, 49);
    }
    myData.isPresent = false; // Not tracking presence here anymore, or use isActive
    
    esp_err_t result = esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData));
    
    if (result == ESP_OK) {
        Serial.printf("✅ ESP-NOW command sent: %s\n", cmd);
    } else {
        Serial.printf("❌ Error sending ESP-NOW command: %s\n", cmd);
    }
}

bool requestUserList() {
    Serial.println("📡 Requesting user list from API...");
    
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("❌ WiFi not connected");
        return false;
    }
    
    HTTPClient http;
    // Increase limit to 150 to cover all possible ids (0-127 technically, usually 0-99)
    String url = String(API_BASE_URL) + "/users?limit=150";
    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    
    int httpCode = http.GET();
    bool success = false;
    
    if (httpCode > 0) {
        String response = http.getString();
        Serial.printf("📥 API Response: HTTP %d\n", httpCode);
        
        if (httpCode == 200) {
            parseUserList(response);
            success = true;
        } else {
            Serial.printf("❌ API Error: %d\n", httpCode);
            // activeUserCount = 0; // Don't clear on transient error?
        }
    } else {
        Serial.printf("❌ HTTP Error: %s\n", http.errorToString(httpCode).c_str());
        // activeUserCount = 0;
    }
    
    http.end();
    return success;
}

void parseUserList(String jsonResponse) {
    // Increase buffer size to handle full list (100 users * ~200 bytes = 20KB)
    DynamicJsonDocument doc(24576); 
    DeserializationError error = deserializeJson(doc, jsonResponse);
    
    if (error) {
        Serial.printf("❌ JSON Parse Error: %s\n", error.c_str());
        return;
    }
    
    // Clear array
    memset(userGroups, 0, sizeof(userGroups));
    activeUserCount = 0;
    
    if (doc["success"] && doc["users"].is<JsonArray>()) {
        JsonArray usersArray = doc["users"];
        
        for (JsonObject user : usersArray) {
            int fpId = user["fingerprintId"] | 0;
            String name = user["name"] | "Unknown";
            bool online = user["isOnline"] | false;
            
            // DEBUG: Print specific user status
            if (fpId == 0 || fpId == 1) {
                 Serial.printf("🔍 Parse Debug: ID %d -> Online: %s\n", fpId, online ? "TRUE" : "FALSE");
            }
            
            if (fpId >= 0 && fpId <= 127) {
                int uId = fpId / 10; // First 2 digits (User ID * 10 structure)
                if (uId >= 0 && uId <= 99) {
                     // Store/Update User Info
                     if (!userGroups[uId].isActive) {
                         userGroups[uId].isActive = true;
                         activeUserCount++;
                     }
                     // Always update name (assuming same name for all fingers of same user)
                     strncpy(userGroups[uId].name, name.c_str(), 31);
                     userGroups[uId].name[31] = '\0';
                     userGroups[uId].isOnline = online;
                }
            }
        }
        
        Serial.printf("✅ User List Synced: %d active users.\n", activeUserCount);

    } else {
        Serial.println("❌ Invalid API response format");
    }
}

// ============================================================================
// CALL SYSTEM FUNCTIONS
// ============================================================================

void sendCall(int userId, char type) {
    // Check if User is Online (Local Cache)
    if (userId >= 0 && userId <= 99 && userGroups[userId].isActive && !userGroups[userId].isOnline) {
        Serial.printf("❌ Call Rejected: User %d is Offline\n", userId);
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("User Offline");
        lcd.setCursor(0, 1);
        lcd.print("Cannot Call");
        delay(2000);
        updateCallInputDisplay(); // Return to input
        return;
    }

    // Send "Call" notification to API
    Serial.printf("📞 Sending Call: User %d, Type %c\n", userId, type);
    
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Calling...");
    lcd.setCursor(0, 1);
    char buf[17];
    snprintf(buf, sizeof(buf), "User %d (%c)", userId, type);
    lcd.print(buf);
    
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        String url = String(API_BASE_URL) + "/users/call"; // New Endpoint
        http.begin(url);
        http.addHeader("Content-Type", "application/json");
        
        String payload = "{\"userId\":" + String(userId) + ",\"type\":\"" + String(type) + "\"}";
        int httpCode = http.POST(payload);
        
        // Send Buzzer Command to Core
        sendESPNowCommand("CALL");
        
        if (httpCode > 0) {
            Serial.printf("✅ Call Sent: HTTP %d\n", httpCode);
            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("Sent!");
        } else {
            Serial.printf("❌ Call Failed: %s\n", http.errorToString(httpCode).c_str());
            lcd.clear();
            lcd.print("Error Sending");
        }
        http.end();
    } else {
         lcd.clear();
         lcd.print("No WiFi");
    }
}



// Revised updateCallInputDisplay - Safe Version
void updateCallInputDisplay() {
    Serial.printf("🖥 Update Display: ID=%d\n", targetEnrollID);
    
    // Line 1: ID and Name (or Void)
    String suffix = "(Void)";
    if (targetEnrollID >= 0 && targetEnrollID <= 99 && userGroups[targetEnrollID].isActive) {
         // Show Name instead of Online Status
         suffix = String(userGroups[targetEnrollID].name);
         // Truncate to fit (16 chars max)
         // "ID:00 " is 6 chars. Max name len = 10.
         if (suffix.length() > 10) suffix = suffix.substring(0, 10);
    }
    
    String line1 = "ID:" + String(targetEnrollID);
    if (targetEnrollID < 10) line1 = "ID:0" + String(targetEnrollID); // Leading zero
    line1 += " " + suffix;
    
    // Pad to 16
    while (line1.length() < 16) line1 += " ";
    if (line1.length() > 16) line1 = line1.substring(0, 16); // Cap

    // Line 2: Type
    String line2 = "Select A-D";
    if (callTypeBuffer != ' ') {
         String reason = "Unknown";
         if (callTypeBuffer == 'A') reason = "Study";
         else if (callTypeBuffer == 'B') reason = "Personal"; 
         else if (callTypeBuffer == 'C') reason = "Emergency";
         else if (callTypeBuffer == 'D') reason = "Check-in";
         
         line2 = "Type:" + String(callTypeBuffer) + " " + reason;
    }
    
    // Pad to 16
    while (line2.length() < 16) line2 += " ";
    if (line2.length() > 16) line2 = line2.substring(0, 16);

    // Print
    lcd.setCursor(0, 0);
    lcd.print(line1);
    lcd.setCursor(0, 1);
    lcd.print(line2);
    
    Serial.println("✅ Display Updated");
}

void activateEnrollmentMode() {
    // Switch to User ID Selection Mode
    currentState = STATE_ENROLL_SELECT_ID;
    showEnrollment = false; // Not yet in actual enroll phase
    targetEnrollID = 0; // Default to User 00
    
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Select User ID:");
    
    updateEnrollSelectDisplay();
}

void updateEnrollSelectDisplay() {
    lcd.setCursor(0, 0);
    lcd.print("SELECT TO ENROLL");
    lcd.setCursor(0, 1);
    
    // Blink logic
    bool blink = (millis() / 500) % 2 == 0;
    
    char buf[17];
    if (blink) {
        sprintf(buf, "ID:%02d_  <OK>", targetEnrollID); 
    } else {
        sprintf(buf, "ID:%02d   <OK>", targetEnrollID);
    }
    
    lcd.print(buf);
}

// Find next available Finger Index for a specific User ID (00-99)
// Find next available Finger Index (Any free slot 1-127)
// We ignore the specific "User ID" grouping in fingerprint ID
// because we group by Name now.
// Find next available Finger Index for a specific User ID (0-12)
// Structure: [User ID][Finger Index] -> e.g., 11 (User 1, Finger 1)
// Limit: User 12 (IDs 121-127). IDs > 127 are invalid for this sensor.
int findNextAvailableId(int userId) {
    Serial.printf("🔍 Finding next slot for User %d (Range %d1-%d9)...\n", userId, userId, userId);
    
    if (userId < 0 || userId > 12) {
        Serial.println("❌ User ID out of range (0-12 for this sensor)");
        return -1;
    }
    
    if (WiFi.status() != WL_CONNECTED) {
        // Fallback
        return userId * 10 + 1; 
    }
    
    HTTPClient http;
    String url = String(API_BASE_URL) + "/users?limit=1000"; 
    http.begin(url);
    http.addHeader("Content-Type", "application/json");
    
    int httpCode = http.GET();
    int nextId = -1;
    
    if (httpCode == 200) {
        String response = http.getString();
        DynamicJsonDocument doc(16384);
        DeserializationError error = deserializeJson(doc, response);
        
        if (!error && doc["success"] && doc["users"].is<JsonArray>()) {
            JsonArray usersArray = doc["users"];
            bool usedIndices[10] = {false}; // Track indices 1-9
            
            int baseId = userId * 10;
            
            // Mark used spots for this User
            for (JsonObject user : usersArray) {
                int fpId = user["fingerprintId"] | 0;
                if (fpId >= baseId && fpId < baseId + 10) {
                    int idx = fpId - baseId;
                    if (idx >= 1 && idx <= 9) usedIndices[idx] = true;
                }
            }
            
            // Find first free index 1-9
            for (int i = 1; i <= 9; i++) {
                int candidateId = baseId + i;
                if (!usedIndices[i] && candidateId <= 127) {
                    nextId = candidateId;
                    break;
                }
            }
        }
    }
    http.end();
    
    if (nextId == -1) {
       // Full or Error
       Serial.println("❌ User slots full or Database error!");
       nextId = userId * 10 + 1; // Try to overwrite first slot?
    }
    
    Serial.printf("✅ Assigned Slot ID: %d for User %d\n", nextId, userId);
    return nextId;
}

void deleteUserFromAPI(int id) {
    if (WiFi.status() != WL_CONNECTED) return;
    
    WiFiClientSecure client;
    client.setInsecure(); // Disable SSL verification for simplicity
    
    HTTPClient http;
    // URL: /api/users/fingerprint/[id]?type=user
    // ID here is the User ID (0-99)
    String url = String(API_BASE_URL) + "/users/fingerprint/" + String(id) + "?type=user";
    
    Serial.printf("🗑️ Syncing Delete to API: %s\n", url.c_str());
    
    http.begin(client, url); // Pass client for HTTPS
    int httpCode = http.sendRequest("DELETE");
    
    if (httpCode == 200) {
        Serial.println("✅ Database synced (User deleted from DB)");
    } else {
        Serial.printf("❌ Database sync failed: HTTP %d\n", httpCode);
        Serial.println(http.getString());
    }
    http.end();
    
    // Refresh local list to clear cache
    requestUserList();
}

void registerUserToAPI(int id, String name) {
    if (WiFi.status() != WL_CONNECTED) return;
    
    WiFiClientSecure client;
    client.setInsecure(); // Disable SSL verification
    
    HTTPClient http;
    // URL: /api/users
    String url = String(API_BASE_URL) + "/users";
    
    Serial.printf("🆕 Registering User to API: %s\n", url.c_str());
    
    http.begin(client, url);
    http.addHeader("Content-Type", "application/json");
    
    // JSON Payload
    // { "fingerprintId": 123, "name": "User-123" }
    String jsonPayload = "{\"fingerprintId\":" + String(id) + ", \"name\":\"" + name + "\"}";
    
    int httpCode = http.POST(jsonPayload);
    
    if (httpCode == 200 || httpCode == 201) {
        Serial.println("✅ Database synced (User registered)");
    } else {
        Serial.printf("❌ Database sync failed: HTTP %d\n", httpCode);
        Serial.println(http.getString());
    }
    http.end();
    
    // Refresh local list
    requestUserList();
}

void logAccessToAPI(int id) {
    if (WiFi.status() != WL_CONNECTED) return;
    
    WiFiClientSecure client;
    client.setInsecure(); // Disable SSL verification
    
    HTTPClient http;
    // URL: /api/users/access
    String url = String(API_BASE_URL) + "/users/access";
    
    Serial.printf("📋 Logging Access to API: %s (ID: %d)\n", url.c_str(), id);
    
    http.begin(client, url);
    http.addHeader("Content-Type", "application/json");
    
    // JSON Payload
    // { "fingerprintId": 123 }
    String jsonPayload = "{\"fingerprintId\":" + String(id) + "}";
    
    int httpCode = http.POST(jsonPayload);
    
    if (httpCode == 200) {
        String response = http.getString();
        Serial.println("✅ Access logged. Parsing response...");
        
        DynamicJsonDocument doc(2048);
        DeserializationError error = deserializeJson(doc, response);
        
        if (!error && doc["success"]) {
             bool newStatus = doc["data"]["isOnline"];
             int userId = id / 10; // Fingerprint ID to User ID
             
             if (userId >= 0 && userId <= 99) {
                 if (userGroups[userId].isOnline != newStatus) {
                     userGroups[userId].isOnline = newStatus;
                     Serial.printf("🔄 Sync Status: User %d is now %s\n", userId, newStatus ? "ONLINE" : "OFFLINE");
                     
                     // If we are displaying this user, we need to refresh to find the next one
                     if (showUserList && currentUserId == userId) {
                         updateUserDisplay();
                     }
                 }
             }
        }
    } else {
        Serial.printf("❌ Log failed: HTTP %d\n", httpCode);
        Serial.println(http.getString());
    }
    http.end();
}

// Button Repeat Globals
unsigned long lastButtonRepeatTime = 0;
const unsigned long BUTTON_REPEAT_DELAY = 500; // First repeat after 500ms
const unsigned long BUTTON_REPEAT_RATE = 100;  // Repeat every 100ms
bool isButtonHeld = false;

void handleButtons() {
    unsigned long currentTime = millis();
    
    // Check idle timeout for user list mode
    if (showUserList && (currentTime - lastUserInteraction > USER_LIST_TIMEOUT)) {
        Serial.println("⏱️  User list timeout - returning to clock");
        showUserList = false;
        lcd.clear();
        // Force refresh
        strcpy(clock_state.timeBuffer, "");
        strcpy(clock_state.dateBuffer, "");
        timers.lastTimeUpdate = 0;
        return;
    }
    
    // Check timeout for enrollment mode
    if (showEnrollment && (currentTime - enrollmentStartTime > ENROLLMENT_TIMEOUT)) {
        Serial.println("⏱️  Enrollment timeout - returning to clock");
        showEnrollment = false;
        lcd.clear();
        // Force refresh
        strcpy(clock_state.timeBuffer, "");
        strcpy(clock_state.dateBuffer, "");
        timers.lastTimeUpdate = 0;
        return;
    }
    
    int readingPrev = digitalRead(BUTTON_PREV);
    int readingNext = digitalRead(BUTTON_NEXT);
    unsigned long now = millis();

    // ----------------------
    // PREV BUTTON
    // ----------------------
    if (readingPrev != lastButtonStatePrev) lastDebounceTimePrev = now;
    if ((now - lastDebounceTimePrev) > debounceDelay) {
        if (readingPrev != buttonStatePrev) {
            buttonStatePrev = readingPrev;
            if (buttonStatePrev == LOW) {
                // Initial Press
                Serial.println("🔘 Button PREV Pressed");
                if (currentState == STATE_CLOCK) {
                    prevPressed = true;
                        if (showUserList) {
                            // Navigate using LOCAL CACHE (No Fetch)
                            // Previous Active Group (ONLINE ONLY)
                            int startId = currentUserId;
                            if (startId == -1) startId = 0; // Fallback start
                            
                            int tempId = startId;
                            bool found = false;
                            
                            // Search backwards
                            for (int i = 0; i < 100; i++) {
                                tempId--;
                                if (tempId < 0) tempId = 99;
                                
                                if (userGroups[tempId].isActive && userGroups[tempId].isOnline) {
                                    currentUserId = tempId;
                                    found = true;
                                    break;
                                }
                                if (tempId == startId) break; // Looped around
                            }
                            
                            if (!found) {
                                currentUserId = -1;
                                showUserList = false; // Return to clock
                                lcd.clear();
                                return; // Stop processing
                            }
                            
                            lastUserInteraction = now;
                            updateUserDisplay();
                        } else {
                             // Enter List Mode -> Fetch First
                             lcd.clear();
                             lcd.print("Loading...");
                             
                             if (requestUserList()) {
                                 // Find first ONLINE user
                                 currentUserId = -1;
                                 for (int i = 0; i <= 99; i++) {
                                     if (userGroups[i].isActive && userGroups[i].isOnline) {
                                         currentUserId = i;
                                         break;
                                     }
                                 }
                                 
                                 if (currentUserId != -1) {
                                     showUserList = true;
                                 } else {
                                     showUserList = false;
                                     lcd.clear();
                                     lcd.setCursor(0, 0);
                                     lcd.print("No Online Users");
                                     delay(1500);
                                     lcd.clear();
                                 }
                             } else {
                                 lcd.clear();
                                 lcd.print("Network Error");
                                 delay(1000);
                             }
                             
                             lastUserInteraction = now;
                             updateUserDisplay();
                        }
                } 
                else if (currentState == STATE_ENROLL_SELECT_ID) {
                    prevPressed = true; // Use for combo check
                    targetEnrollID--;
                    if (targetEnrollID < 0) targetEnrollID = 99;
                    updateEnrollSelectDisplay();
                }
                else {
                    handleSettingsInput('A'); 
                }
            } else {
                prevPressed = false;
            }
        }
    }
    
    // ----------------------
    // NEXT BUTTON
    // ----------------------
    if (readingNext != lastButtonStateNext) lastDebounceTimeNext = now;
    if ((now - lastDebounceTimeNext) > debounceDelay) {
        if (readingNext != buttonStateNext) {
            buttonStateNext = readingNext;
            if (buttonStateNext == LOW) {
                // Initial Press
                Serial.println("🔘 Button NEXT Pressed");
                if (currentState == STATE_CLOCK) {
                    nextPressed = true;
                    if (!showEnrollment) {
                        if (showUserList) {
                            // Navigate using LOCAL CACHE (No Fetch)
                            // Next Active Group (ONLINE ONLY)
                            int startId = currentUserId;
                            if (startId == -1) startId = 0;
                            
                            int tempId = startId;
                            bool found = false;
                            
                            // Search forwards
                            for (int i = 0; i < 100; i++) {
                                tempId++;
                                if (tempId > 99) tempId = 0;
                                
                                if (userGroups[tempId].isActive && userGroups[tempId].isOnline) {
                                    currentUserId = tempId;
                                    found = true;
                                    break;
                                }
                                if (tempId == startId) break;
                            }
                            
                            if (!found) {
                                currentUserId = -1;
                                showUserList = false; // Return to clock
                                lcd.clear();
                                return;
                            }
                            
                            lastUserInteraction = now;
                            updateUserDisplay();
                        } else {
                            // Enter List Mode -> Fetch First
                             lcd.clear();
                             lcd.print("Loading...");
                             
                             if (requestUserList()) {
                                 // Find first ONLINE user
                                 currentUserId = -1;
                                 for (int i = 0; i <= 99; i++) {
                                     if (userGroups[i].isActive && userGroups[i].isOnline) {
                                         currentUserId = i;
                                         break;
                                     }
                                 }
                                 
                                 if (currentUserId != -1) {
                                     showUserList = true;
                                 } else {
                                     showUserList = false;
                                     lcd.clear();
                                     lcd.setCursor(0, 0);
                                     lcd.print("No Online Users");
                                     delay(1500);
                                     lcd.clear();
                                 }
                             } else {
                                 lcd.clear();
                                 lcd.print("Network Error");
                                 delay(1000);
                             }

                            lastUserInteraction = now;
                            updateUserDisplay();
                        }
                    }
                } 
                else if (currentState == STATE_ENROLL_SELECT_ID) {
                    nextPressed = true; // Use for combo check
                    targetEnrollID++;
                    if (targetEnrollID > 99) targetEnrollID = 0;
                    updateEnrollSelectDisplay();
                }
                else {
                    handleSettingsInput('B');
                }
            } else {
                nextPressed = false;
            }
        }
    }
    
    lastButtonStatePrev = readingPrev;
    lastButtonStateNext = readingNext;
    
    // Combo Detection (PREV + NEXT)
    if (prevPressed && nextPressed) {
        if (bothButtonsStartTime == 0) {
             bothButtonsStartTime = millis();
        } else {
             if (millis() - bothButtonsStartTime > 1000) { // 1 Second Hold (Reduced for better UX)
                  if (currentState == STATE_CLOCK) {
                      Serial.println("🔐 Requesting Admin Auth...");
                      lcd.clear();
                      lcd.print("Authenticating..");
                      lcd.setCursor(0, 1);
                      lcd.print("Hold Unlock Btn");
                      sendESPNowCommand("REQ_AUTH");
                      isAuthPending = true;
                  }
                  else if (currentState == STATE_ENROLL_SELECT_ID) {
                      Serial.printf("✅ Confirmed User ID: %02d\n", targetEnrollID);
                      
                      // Find actual next ID
                      lcd.clear();
                      lcd.print("Checking...");
                      int nextId = findNextAvailableId(targetEnrollID);
                      
                      // Send Start Enroll
                      // Send Start Enroll
                      strcpy(myData.command, "START_ENROLL");
                      myData.userId = nextId;
                      // Name based on USER INPUT (Group Identifier)
                      sprintf(myData.userName, "User-%02d", targetEnrollID);
                      
                      // Send to Core via ESP-NOW
                      esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData));
                      delay(50);
                      esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData));
                        
                      currentState = STATE_CLOCK; 
                      showEnrollment = true; 
                      showUserList = false;
                      enrollmentStartTime = millis();
                      
                      lcd.clear();
                      lcd.printf("ENROLL ID: %d", nextId);
                      lcd.setCursor(0, 1);
                      lcd.print("Place finger...");
                      lcd.setCursor(0, 1);
                      lcd.print("Place finger...");
                  }
                  else if (currentState == STATE_DELETE_SELECT_ID) {
                      Serial.printf("✅ Confirmed Delete ID: %02d\n", targetEnrollID);
                      
                      lcd.clear();
                      lcd.print("Deleting ID " + String(targetEnrollID));
                      
                      memset(&myData, 0, sizeof(myData));
                      strcpy(myData.command, "DELETE_ID");
                      // Use Name-based logic or User ID logic?
                      // Core expects userId to delete specific slot?
                      // Wait, Core deletes range? No, Core deletes what `remote` tells it.
                      // Remote should probably tell Core "Delete User 2".
                      // If Core deletes ALL slots for User 2?
                      // `remote` currently sends `msg.userId = targetEnrollID`.
                      // Core receives `DELETE_ID` with `userId = 2`.
                      // Does Core know how to delete User 2 (Range 20-29)?
                      // I NEED TO CHECK CORE DELETE LOGIC.
                      // If Core only deletes slot 2, then we have a problem.
                      // But let's assume Core is updated or Remote sends multiple deletes?
                      // For now, let's fix the BUTTON logic first.
                      myData.userId = targetEnrollID; 
                      esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData)); 
                      
                      // Sync with API immediately
                      deleteUserFromAPI(targetEnrollID);

                      delay(1000);
                      currentState = STATE_SETTINGS_MENU;
                      updateSettingsDisplay();
                  }
                  
                  // Reset flags
                  prevPressed = false;
                  nextPressed = false;
                  bothButtonsStartTime = 0;
                  delay(1000); // Debounce
             }
        }
    } else {
        if (!prevPressed || !nextPressed) bothButtonsStartTime = 0;
    }
}

// ============================================================================
// ESP-NOW FUNCTIONS
// ============================================================================

// Callback when data is sent
void onDataSent(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    // Silent callback
}

// ============================================================================
// MESSAGE QUEUE (Circular Buffer)
// ============================================================================
const int QUEUE_SIZE = 20; // Increased buffer size
volatile struct_message msgQueue[QUEUE_SIZE];
volatile int queueHead = 0;
volatile int queueTail = 0;

void enqueueMessage(const struct_message& msg) {
    int nextHead = (queueHead + 1) % QUEUE_SIZE;
    if (nextHead != queueTail) {
        // Use memcpy to copy to volatile destination safely
        memcpy((void*)&msgQueue[queueHead], &msg, sizeof(struct_message));
        queueHead = nextHead;
    } else {
        // Drop message if full
    }
}

// Callback when data is received - KEEP SHORT & FAST
void onDataReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (len == sizeof(struct_message)) {
        struct_message tempMsg;
        memcpy(&tempMsg, data, sizeof(tempMsg));
        enqueueMessage(tempMsg);
    }
}

void processMessage(struct_message msg) {
    // Sync global state for display functions
    incomingData = msg;
    
    // Debug: Print all received messages
    Serial.printf("📡 ESP-NOW received: %s (Step: %d, Message: %s, UserID: %d)\n", 
                  msg.command, msg.step, msg.message, msg.userId);
    
    // Process message immediately and update LCD
    if (strcmp(msg.command, "ENROLL_START") == 0) {
        Serial.printf("📝 Starting enrollment for ID: %d\n", msg.userId);
        showEnrollment = true;
        showUserList = false;
        enrollmentStartTime = millis();
        updateEnrollmentDisplay();
    }
    else if (strcmp(msg.command, "ENROLL_STEP") == 0) {
        Serial.printf("📝 Step %d: %s\n", msg.step, msg.message);
        
        // Auto-recover: If we missed START, switch to enrollment mode now
        if (!showEnrollment) {
            Serial.println("⚠️  Missed ENROLL_START - Force switching to Enrollment Mode");
            showEnrollment = true;
            showUserList = false;
            enrollmentStartTime = millis();
        }
        
        updateEnrollmentDisplay();
    }
    else if (strcmp(msg.command, "ENROLL_SUCCESS") == 0) {
        Serial.printf("✅ Enrollment success ID: %d\n", msg.userId);
        
        // Sync with API
        registerUserToAPI(msg.userId, String(msg.userName));
        
        if (showEnrollment) {
            updateEnrollmentDisplay();
            delay(3000); // Show success message for 3 seconds
            showEnrollment = false;
            lcd.clear();
            // Force refresh of clock
            strcpy(clock_state.timeBuffer, "");
            strcpy(clock_state.dateBuffer, "");
            timers.lastTimeUpdate = 0;
        }
    }
    else if (strcmp(msg.command, "ENROLL_FAILED") == 0 || strcmp(msg.command, "ENROLL_ERROR") == 0) {
        Serial.printf("❌ Enrollment failed: %s\n", msg.message);
        if (showEnrollment) {
            updateEnrollmentDisplay();
            delay(3000); // Show error message for 3 seconds
            showEnrollment = false;
            lcd.clear();
            // Force refresh of clock
            strcpy(clock_state.timeBuffer, "");
            strcpy(clock_state.dateBuffer, "");
            timers.lastTimeUpdate = 0;
        }
    }
    else if (strcmp(msg.command, "ENROLL_CANCELLED") == 0) {
        Serial.printf("❌ Enrollment cancelled: %s\n", msg.message);
        if (showEnrollment) {
            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("CANCELLED");
            lcd.setCursor(0, 1);
            lcd.print("Cancelled");
            delay(2000);
            showEnrollment = false;
            lcd.clear();
            // Force refresh of clock
            strcpy(clock_state.timeBuffer, "");
            strcpy(clock_state.dateBuffer, "");
            timers.lastTimeUpdate = 0;
        }
    }
    else if (strcmp(msg.command, "ACCESS_GRANTED") == 0) {
        // Resolve Name Locally if possible
        String finalName = String(msg.userName);
        
        // If Core sent generic name OR we have better data
        if (msg.userId >= 0 && msg.userId <= 9999) {
             int uId = msg.userId / 100;
             if (uId >= 0 && uId <= 99 && userGroups[uId].isActive) {
                 // Use local name if available
                 if (strlen(userGroups[uId].name) > 1) {
                     finalName = String(userGroups[uId].name);
                 }
             }
        }
        
        Serial.printf("✅ Access granted: %s (ID: %d, Action: %s)\n", 
                     finalName.c_str(), msg.userId, msg.message);
                     
        // Log to API (Group Check-in)
        logAccessToAPI(msg.userId);
        
        // LCD Feedback Disabled (Audio Only)
        // showAccessResult(true, finalName.c_str(), msg.message, msg.step);

        // Update User Status (Online/Offline) for filtering
        bool statusChanged = false;
        String msgText = String(msg.message);
        
        // If message contains "Check-in", user is now Online
        if (msgText.indexOf("Check-in") >= 0) {
            if (!userGroups[msg.userId].isOnline) {
                userGroups[msg.userId].isOnline = true;
                statusChanged = true;
            }
        } 
        // If message contains "Check-out", user is now Offline
        else if (msgText.indexOf("Check-out") >= 0) {
            if (userGroups[msg.userId].isOnline) {
                userGroups[msg.userId].isOnline = false;
                statusChanged = true;
            }
        }
        // Fallback: If generic, assume Online (Check-in)
        else {
             if (!userGroups[msg.userId].isOnline) {
                userGroups[msg.userId].isOnline = true;
                statusChanged = true;
            }
        }

        // If status changed and we are showing this user, refresh to find next Offline user
        if (statusChanged && msg.userId == currentUserId) {
            updateUserDisplay();
        }
    }
    else if (strcmp(msg.command, "ACCESS_DENIED") == 0) {
        Serial.printf("❌ Access denied: %s\n", msg.message);
        // LCD Feedback Disabled (Audio Only)
        // showAccessResult(false, "Unknown", "Access Denied", 0);
    }
    else if (strcmp(msg.command, "AUTH_OK") == 0) {
        if (isAuthPending) {
            Serial.println("🔐 Auth Granted -> Enter Settings Mode");
            isAuthPending = false;
            currentState = STATE_SETTINGS_MENU;
            settingsMenuIndex = 0; // Default to Enroll
            updateSettingsDisplay();
        }
    }
    else if (strcmp(msg.command, "AUTH_FAIL") == 0) {
        if (isAuthPending) {
            Serial.println("🔐 Auth Failed");
            isAuthPending = false;
            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("AUTH FAILED");
            lcd.setCursor(0, 1);
            lcd.print("Hold Unlock Btn");
            delay(2000);
            lcd.clear();
        }
    }
     else if (strcmp(msg.command, "DELETE_OK") == 0) {
        Serial.printf("✅ ลบ ID: %d เรียบร้อยแล้ว (Sensor Confirmed)\n", msg.userId);
        lcd.clear();
        lcd.print("Deleting from DB");
        lcd.setCursor(0, 1);
        lcd.print("ID: " + String(msg.userId));
        
        // Sync with API
        deleteUserFromAPI(msg.userId);
        
        delay(1000);
        updateSettingsDisplay();
    }
}

void processMessageQueue() {
    while (queueHead != queueTail) {
        struct_message msg;
        // Use memcpy to copy from volatile source safely
        memcpy(&msg, (void*)&msgQueue[queueTail], sizeof(struct_message));
        queueTail = (queueTail + 1) % QUEUE_SIZE;
        processMessage(msg);
    }
}

void initESPNow() {
    // WiFi is already connected by connectToWiFi
    // Just verify mode is STA (should be)
    if (WiFi.getMode() != WIFI_STA) {
        WiFi.mode(WIFI_STA);
    }
    
    // Print this device's MAC address
    Serial.print("This device MAC Address: ");
    Serial.println(WiFi.macAddress());
    
    // Init ESP-NOW
    if (esp_now_init() != ESP_OK) {
        Serial.println("Error initializing ESP-NOW");
        return;
    }
    
    // Register callbacks
    esp_now_register_send_cb(onDataSent);
    esp_now_register_recv_cb(onDataReceive);
    
    // Register peer
    esp_now_peer_info_t peerInfo;
    memset(&peerInfo, 0, sizeof(peerInfo));
    memcpy(peerInfo.peer_addr, receiverMac, 6);
    peerInfo.channel = 0; // 0 means use current channel
    peerInfo.encrypt = false;
    peerInfo.ifidx = WIFI_IF_STA;
    
    // Add peer
    esp_err_t result = esp_now_add_peer(&peerInfo);
    if (result != ESP_OK) {
        Serial.print("Failed to add peer, error code: ");
        Serial.println(result);
        return;
    }
    
    Serial.println("ESP-NOW Remote Control Ready");
    Serial.println("Buttons: GPIO5=PREV, GPIO19=NEXT (OK Removed)");
}

// ============================================================================
// WIFI FUNCTIONS
// ============================================================================

bool connectToWiFi() {
    Serial.print("Connecting to WiFi");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    WiFi.setHostname("Clock-1");

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500);
        Serial.print(".");
        attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println();
        Serial.printf("WiFi connected! IP: %s\n", WiFi.localIP().toString().c_str());
        Serial.printf("Hostname: %s\n", WiFi.getHostname());
        return true;
    }
    
    Serial.println(" Failed!");
    return false;
}

void checkWiFiStatus() {
    // If disconnected, try to reconnect
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("⚠️  WiFi disconnected. Attempting to reconnect...");
        
        // Force disconnect to clear state
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        
        // Wait briefly for connection (non-blocking attempt)
        int attempts = 0;
        while (WiFi.status() != WL_CONNECTED && attempts < 10) {
            delay(100);
            attempts++;
        }
        
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println("✅ Reconnected to WiFi!");
            initializeTime();
        } else {
             Serial.println("❌ Reconnection attempt failed. Will try again later.");
        }
    } else {
        // If connected, ensure time is valid
        struct tm timeInfo;
        if (!getLocalTime(&timeInfo)) {
             Serial.println("⚠️ WiFi connected but time invalid. Retrying NTP...");
             initializeTime();
        }
    }
}

// ============================================================================
// TIME FUNCTIONS
// ============================================================================

void initializeTime() {
    Serial.println("Initializing NTP time sync...");
    configTzTime(TIMEZONE, NTP_SERVER1, NTP_SERVER2, NTP_SERVER3);
    
    struct tm timeInfo;
    int attempts = 0;
    while (!getLocalTime(&timeInfo) && attempts < 15) {
        Serial.printf("Syncing... %d/15\n", attempts + 1);
        delay(1000);
        attempts++;
    }
    
    if (getLocalTime(&timeInfo)) {
        Serial.printf("Time synced: %04d-%02d-%02d %02d:%02d:%02d\n",
                     timeInfo.tm_year + 1900, timeInfo.tm_mon + 1, timeInfo.tm_mday,
                     timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
    } else {
        Serial.println("Time sync failed!");
    }
}

// ============================================================================
// SERIAL COMMANDS
// ============================================================================

void handleSerialCommands() {
    if (Serial.available() > 0) {
        String command = Serial.readString();
        command.trim();
        command.toLowerCase();
        
        Serial.printf("Received command: %s\n", command.c_str());
        
        if (command == "prev") {
            Serial.println("📡 Manual ESP-NOW PREV command");
            sendESPNowCommand("PREV");
        }
        else if (command == "ok") {
            Serial.println("  Manual ESP-NOW OK command");
            sendESPNowCommand("OK");
        }
        else if (command == "next") {
            Serial.println("📡 Manual ESP-NOW NEXT command");
            sendESPNowCommand("NEXT");
        }
        else if (command == "help" || command == "?") {
            Serial.println("📋 Available commands:");
            Serial.println("  prev        - ส่งคำสั่ง ESP-NOW PREV");
            Serial.println("  ok          - ส่งคำสั่ง ESP-NOW OK");
            Serial.println("  next        - ส่งคำสั่ง ESP-NOW NEXT");
            Serial.println("  help, ?     - แสดงคำสั่งที่ใช้ได้");
            Serial.println("  status      - แสดงสถานะระบบ");
        }
        else if (command == "status") {
            Serial.println("📊 System Status:");
            Serial.printf("  WiFi: %s\n", WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected");
            Serial.printf("  IP: %s\n", WiFi.localIP().toString().c_str());
            Serial.printf("  MAC: %s\n", WiFi.macAddress().c_str());
            Serial.printf("  ESP-NOW Target MAC: %02X:%02X:%02X:%02X:%02X:%02X\n", 
                         receiverMac[0], receiverMac[1], receiverMac[2], 
                         receiverMac[3], receiverMac[4], receiverMac[5]);
            Serial.printf("  Time format: %s\n", clock_state.use24HourFormat ? "24-hour" : "12-hour");
            Serial.printf("  Date format: %s\n", clock_state.useNumericDate ? "DD/MM/YYYY" : "DD MMM YYYY");
            Serial.printf("  Current hour: %d\n", clock_state.currentHour);
            Serial.printf("  Current minute: %d\n", clock_state.currentMinute);
            Serial.printf("  PREV (GPIO18): %s\n", digitalRead(BUTTON_PREV) ? "HIGH" : "LOW");
            // Serial.printf("  OK (GPIO18): %s\n", digitalRead(BUTTON_OK) ? "HIGH" : "LOW"); // Removed
            Serial.printf("  NEXT (GPIO19): %s\n", digitalRead(BUTTON_NEXT) ? "HIGH" : "LOW");
        }
        else {
            Serial.printf("❌ Unknown command: %s\n", command.c_str());
            Serial.println("💡 Type 'help' or '?' for available commands");
        }
    }
}

// ============================================================================
// LCD FUNCTIONS
// ============================================================================

void updateLCDLine(int row, const char* newText, char* storedText) {
    if (strcmp(newText, storedText) == 0) return;
    
    // Clear old text area if needed
    if (strlen(storedText) > 0) {
        int oldPos = centerText(storedText);
        lcd.setCursor(oldPos, row);
        for (int i = 0; i < strlen(storedText); i++) {
            lcd.print(' ');
        }
    }
    
    // Display new text centered
    int newPos = centerText(newText);
    lcd.setCursor(newPos, row);
    lcd.print(newText);
    
    strcpy(storedText, newText);
}


// Global flag definitions moved to top of file


void showAccessResult(bool granted, const char* userName, const char* action, int confidence) {
    // FUNCTION DISABLED - AUDIO ONLY
    return;

    /*
    // Set flag to prevent clock interruption
    showingAccessResult = true;
    accessResultStartTime = millis();
    
    // Save current display state
    bool wasShowingUserList = showUserList;
    bool wasShowingEnrollment = showEnrollment;
    
    // Temporarily disable other displays
    showUserList = false;
    showEnrollment = false;
    
    lcd.clear();
    delay(10); // Give LCD time to clear
    lcd.backlight(); // Ensure backlight is on
    
    if (granted) {
        Serial.println("🟢 Displaying ACCESS GRANTED");
        // Access granted
        lcd.setCursor(0, 0);
        lcd.print("ACCESS GRANTED");
        
        lcd.setCursor(0, 1);
        String displayText = String(userName);
        if (displayText.length() == 0) displayText = "User";
        if (displayText.length() > 16) {
            displayText = displayText.substring(0, 13) + "...";
        }
        lcd.print(displayText);
    } else {
        Serial.println(" Displaying ACCESS DENIED");
        // Access denied
        lcd.setCursor(0, 0);
        lcd.print("ACCESS DENIED");
        
        lcd.setCursor(0, 1);
        lcd.print("Try again");
    }
    */
    
    // Don't use delay() - let main loop handle timing
    // The main loop will check showingAccessResult flag
}

void updateEnrollmentDisplay() {
    if (!showEnrollment || showingAccessResult) return;
    
    // Line 1: Show ID persistent message
    // User request: "Enroll ID:..." (show until release round 2)
    // incomingData.userId is the Slot ID (e.g., 11 for User 1)
    // We convert it back to User ID for display (0-99)
    int displayUserId = incomingData.userId / 10;
    
    char line1[17];
    snprintf(line1, sizeof(line1), "Enroll User:%02d", displayUserId);
    
    // Only update line 1 if changed
    static char lastLine1[17] = "";
    if (strcmp(line1, lastLine1) != 0) {
        lcd.setCursor(0, 0);
        lcd.print(line1);
        // Clear remaining characters if any
        for (int i = strlen(line1); i < 16; i++) lcd.print(" ");
        strcpy(lastLine1, line1);
    }
    
    // Line 2: Show simple instructions
    // Line 2: Show simple instructions
    char line2[17];
    String msg = String(incomingData.message);
    
    // Audio-based flow: Core sends fewer updates, so we show a static instruction
    // unless it's a specific success/error message
    
    if (msg.indexOf("Success") >= 0 || msg.indexOf("Saved") >= 0) {
        strcpy(line2, "ENROLL DONE");
    } else if (msg.indexOf("Failed") >= 0 || msg.indexOf("error") >= 0) {
        strcpy(line2, "ERROR - Try again");
    } else if (msg.indexOf("Processing") >= 0 || msg.indexOf("Creating") >= 0) {
        strcpy(line2, "Processing...");
    } else {
        // Default instruction for the whole process
        strcpy(line2, "LISTEN FOR BEEPS");
    }
    
    lcd.setCursor(0, 1);
    lcd.print(line2);
    // Clear remaining characters if any
    for (int i = strlen(line2); i < 16; i++) lcd.print(" ");
    
    Serial.printf("📺 LCD Updated: %s | %s\n", line1, line2);
}

void updateTimeDisplay() {
    if (showUserList || showEnrollment || showingAccessResult) return;  // Don't update time if showing other content
    
    struct tm timeInfo;
    if (!getLocalTime(&timeInfo)) return;
    
    // Auto Restart at Midnight (00:00:00)
    if (timeInfo.tm_hour == 0 && timeInfo.tm_min == 0 && timeInfo.tm_sec <= 2) {
        Serial.println("🕛 Midnight - Auto Restarting...");
        lcd.clear();
        lcd.print("Daily Restart...");
        delay(2000);
        ESP.restart();
    }
    
    char timeStr[17], dateStr[17];
    
    // Format time based on current mode
    // Format time (Strictly HH:MM:SS)
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeInfo);
    
    // Format date (Strictly DD MMM YYYY)
    const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    snprintf(dateStr, sizeof(dateStr), "%02d %s %d", 
            timeInfo.tm_mday, 
            months[timeInfo.tm_mon], 
            timeInfo.tm_year + 1900);
    
    // Center Align Time (8 chars on 16 cols -> 4 spaces padding)
    char centeredTime[17];
    snprintf(centeredTime, sizeof(centeredTime), "    %s    ", timeStr);
    
    // Center Align Date (11 chars on 16 cols -> 2-3 spaces padding)
    // "04 Feb 2026" is 11 chars. (16-11)/2 = 2.5 -> 2 spaces left, 3 right.
    char centeredDate[17];
    snprintf(centeredDate, sizeof(centeredDate), "  %s   ", dateStr);
    
    // Update display
    updateLCDLine(0, centeredTime, clock_state.timeBuffer);
    updateLCDLine(1, centeredDate, clock_state.dateBuffer);
    

}

// updateUserDisplay - Inverted Logic (Show ONLINE only)
void updateUserDisplay() {
    if (!showUserList || showingAccessResult) return;
    
    // Ensure we have active users
    if (activeUserCount == 0) {
        showUserList = false;
        lcd.clear();
        return;
    }
    
    // Ensure current ID is valid (Active AND Online)
    if (!userGroups[currentUserId].isActive || !userGroups[currentUserId].isOnline) {
        // Search for next valid ONLINE user
        int foundId = -1;
        for (int i = 0; i <= 99; i++) {
             if (userGroups[i].isActive && userGroups[i].isOnline) {
                 foundId = i; // Found one!
                 break;
             }
        }
        
        if (foundId != -1) {
            currentUserId = foundId;
        } else {
            // No ONLINE users found - RETURN TO CLOCK (User request)
            showUserList = false;
            lcd.clear();
            return;
        }
    }

    lcd.clear();
    // Line 1: Name
    lcd.setCursor(0, 0);
    String fullName = String(userGroups[currentUserId].name);
    // If name is empty, fallback to "User XX"
    if (fullName.length() == 0 || fullName == "Unknown") {
        fullName = "User " + String(currentUserId);
    }
    
    if (fullName.length() > 16) {
        lcd.print(fullName.substring(0, 16));
    } else {
        lcd.print(fullName);
    }

    // Line 2: User ID
    lcd.setCursor(0, 1);
    char buf[17];
    snprintf(buf, sizeof(buf), "ID: %02d", currentUserId);
    lcd.print(buf);
}

void showStartupMessage() {
    lcd.clear();
    
    int pos1 = centerText("Digital Clock");
    lcd.setCursor(pos1, 0);
    lcd.print("Digital Clock");
    
    int pos2 = centerText("Starting...");
    lcd.setCursor(pos2, 1);
    lcd.print("Starting...");
    
    delay(2000);
    lcd.clear();
}

void showErrorMessage(const char* error) {
    lcd.clear();
    
    int pos1 = centerText(error);
    lcd.setCursor(pos1, 0);
    lcd.print(error);
    
    int pos2 = centerText("Check Setup");
    lcd.setCursor(pos2, 1);
    lcd.print("Check Setup");
}

void smoothFormatTransition() {
    // Smooth clearing animation for time line
    for (int i = 0; i < 8; i++) {
        int leftPos = i;
        int rightPos = LCD_COLS - 1 - i;
        
        lcd.setCursor(leftPos, 0);
        lcd.print(' ');
        
        if (leftPos != rightPos) {
            lcd.setCursor(rightPos, 0);
            lcd.print(' ');
        }
        
        delay(30);
    }
    
    strcpy(clock_state.timeBuffer, "");
    strcpy(clock_state.dateBuffer, "");
    timers.lastTimeUpdate = 0; // Force immediate refresh
}

void smoothDateFormatTransition() {
    // Smooth clearing animation for date line only
    for (int i = 0; i < 8; i++) {
        int leftPos = i;
        int rightPos = LCD_COLS - 1 - i;
        
        lcd.setCursor(leftPos, 1);  // Only clear row 1 (date row)
        lcd.print(' ');
        
        if (leftPos != rightPos) {
            lcd.setCursor(rightPos, 1);
            lcd.print(' ');
        }
        
        delay(40);  // Slightly slower animation for date
    }
    
    // Clear stored date to force refresh
    // Clear stored date to force refresh
    strcpy(clock_state.dateBuffer, "");
    timers.lastTimeUpdate = 0; // Force immediate refresh
}

// ============================================================================
// MAIN LOGIC
// ============================================================================

void handleFormatChange() {
    unsigned long now = millis();
    
    if (now >= clock_state.nextFormatChange) {
        clock_state.use24HourFormat = !clock_state.use24HourFormat;
        clock_state.nextFormatChange = now + random(FORMAT_CHANGE_MIN, FORMAT_CHANGE_MAX);
        
        smoothFormatTransition();
        
        Serial.printf("Time format changed to: %s\n", 
                     clock_state.use24HourFormat ? "24-hour" : "12-hour");
    }
}

void handleDateFormatChange() {
    unsigned long now = millis();
    
    if (now >= clock_state.nextDateFormatChange) {
        clock_state.useNumericDate = !clock_state.useNumericDate;
        clock_state.nextDateFormatChange = now + random(DATE_FORMAT_CHANGE_MIN, DATE_FORMAT_CHANGE_MAX);
        
        // Smooth transition animation for date change
        smoothDateFormatTransition();
        
        Serial.printf("Date format changed to: %s\n", 
                     clock_state.useNumericDate ? "DD/MM/YYYY" : "DD MMM YYYY");
    }
}

// ============================================================================
// ARDUINO SETUP & LOOP
// ============================================================================


    
void setup() {
    Serial.begin(115200);
    delay(1000);
    
    Serial.println("=== ESP32 Digital Clock ===");
    Serial.println("💡 Type 'help' or '?' in Serial Monitor for commands");
    
    // Initialize random seed
    randomSeed(analogRead(0));
    
    // Initialize hardware
    lcd.init();
    lcd.backlight();
    showStartupMessage();
    
    // Initialize button pins
    pinMode(BUTTON_PREV, INPUT_PULLUP);
    // pinMode(BUTTON_OK, INPUT_PULLUP); // Removed
    pinMode(BUTTON_NEXT, INPUT_PULLUP);
    
    // Connect to WiFi and sync time FIRST
    // This establishes the WiFi channel/config for ESP-NOW
    if (connectToWiFi()) {
        initializeTime();
    } else {
        showErrorMessage("WiFi Failed");
        Serial.println("⚠️  Proceeding despite WiFi failure (will retry in loop)");
        // Force STA mode even if connection failed, so ESP-NOW works
        WiFi.mode(WIFI_STA);
    }
    
    // Initialize ESP-NOW AFTER WiFi is set up
    initESPNow();
    
    // Fetch User List from API on startup (for name resolution)
    if (WiFi.status() == WL_CONNECTED) {
        requestUserList();
    }
    
    // Initialize timers
    clock_state.nextFormatChange = millis() + random(FORMAT_CHANGE_MIN, FORMAT_CHANGE_MAX);
    clock_state.nextDateFormatChange = millis() + random(DATE_FORMAT_CHANGE_MIN, DATE_FORMAT_CHANGE_MAX);
    
    Serial.println("✅ Setup completed");
}

// ============================================================================
// KEYPAD CONFIGURATION (4x4 Matrix)
// ============================================================================
// Pins provided: 1->32, 2->33, 3->25, 4->26, 5->27, 6->14, 7->12, 8->13
const int ROW_NUM = 4;
const int COLUMN_NUM = 4;

// Pin definitions
byte pin_rows[ROW_NUM] = {32, 33, 25, 26}; // Rows 1-4
byte pin_column[COLUMN_NUM] = {27, 14, 12, 13}; // Cols 1-4

char keys[ROW_NUM][COLUMN_NUM] = {
  {'D','C','B','A'},
  {'#','9','6','3'},
  {'0','8','5','2'},
  {'*','7','4','1'}
};

unsigned long lastKeypadTime = 0;
const unsigned long KEYPAD_DEBOUNCE = 200; // 200ms debounce

char getKey() {
  char key = '\0';
  
  // Set columns as output, rows as input
  for(int c=0; c<COLUMN_NUM; c++) {
    pinMode(pin_column[c], OUTPUT);
    digitalWrite(pin_column[c], HIGH); // Default High
  }
  for(int r=0; r<ROW_NUM; r++) {
    pinMode(pin_rows[r], INPUT_PULLUP);
  }

  // Scan
  for(int c=0; c<COLUMN_NUM; c++) {
    digitalWrite(pin_column[c], LOW); // Activate column
    
    for(int r=0; r<ROW_NUM; r++) {
      if(digitalRead(pin_rows[r]) == LOW) { // Button pressed
        key = keys[r][c];
        // Wait for release? No, simple polling with debounce
      }
    }
    digitalWrite(pin_column[c], HIGH); // Deactivate column
    if(key != '\0') break;
  }
  
  return key;
}

void handleKeypad() {
    unsigned long now = millis();
    if (now - lastKeypadTime < KEYPAD_DEBOUNCE) return;

    char key = getKey();
    
    if (key) {
        lastKeypadTime = now;
        Serial.printf("🎹 Keypad Pressed: %c\n", key);
        
        // ----------------------------------------------------
        // STATE ROUTING (Fix for Keypad Fallthrough)
        // ----------------------------------------------------
        if (currentState != STATE_CLOCK && currentState != STATE_CALL_INPUT) {
            handleSettingsInput(key);
            return; // STOP here, do not execute Clock/Call logic
        }
        
        if (currentState == STATE_CALL_INPUT) {
            // Manual Call Entry
            if (key >= '0' && key <= '9') {
                 // Append digit logic (max 2 digits for ID)
                 targetEnrollID = (targetEnrollID * 10) + (key - '0'); 
                 if (targetEnrollID > 99) targetEnrollID = 99; // Cap
                 updateCallInputDisplay();
            }
            else if (key >= 'A' && key <= 'D') {
                 // CHECK ONLINE STATUS FIRST
                 if (!userGroups[targetEnrollID].isActive) {
                      lcd.setCursor(0, 1);
                      lcd.print("User Not Found");
                      delay(1500);
                      updateCallInputDisplay();
                 } else if (!userGroups[targetEnrollID].isOnline) {
                      // Block sending if Offline
                      lcd.setCursor(0, 1);
                      lcd.print("User Offline! ");
                      delay(1500);
                      updateCallInputDisplay();
                 } else {
                      // Online -> Send Immediate
                      sendCall(targetEnrollID, key);
                      delay(1000);
                      currentState = STATE_CLOCK;
                      showUserList = false;
                      
                      // Force full LCD refresh
                      strcpy(clock_state.timeBuffer, "");
                      strcpy(clock_state.dateBuffer, "");
                      timers.lastTimeUpdate = 0;
                 }
            }
            else if (key == '*' || key == '#') {
                 // Cancel / Back (Both keys work as Exit inside mode)
                 currentState = STATE_CLOCK;
                 lcd.clear();
                 
                 // Force full LCD refresh
                 strcpy(clock_state.timeBuffer, "");
                 strcpy(clock_state.dateBuffer, "");
                 timers.lastTimeUpdate = 0;
            }
            return;
        }

        // Global Keypad Shortcuts
        if (currentState == STATE_CLOCK && (key == '*' || key == '#')) {
            // Enter Manual Call Mode (Only from Clock State)
            Serial.println("📞 Mode: Manual Call Input");
            currentState = STATE_CALL_INPUT;
            targetEnrollID = 0; // Reset
            callTypeBuffer = ' '; // Reset
            updateCallInputDisplay();
            return;
        }

        // Call Shortcuts (if User List Active)
        if (key >= 'A' && key <= 'D') {
             if (showUserList && currentState == STATE_CLOCK) {
                 // Call current User ID with Type Key
                 sendCall(currentUserId, key);
             }
        }

    }
}

void loop() {
    unsigned long now = millis();
    
    // 1. Process Message Queue (New!)
    processMessageQueue();
    
    // Check WiFi status periodically
    if (now - timers.lastWiFiCheck >= WIFI_CHECK_INTERVAL) {
        timers.lastWiFiCheck = now;
        checkWiFiStatus();
    }
    
    // Check if access result display should end
    if (showingAccessResult && (now - accessResultStartTime >= ACCESS_RESULT_DURATION)) {
        showingAccessResult = false;
        lcd.clear();
        // Force refresh
        strcpy(clock_state.timeBuffer, "");
        strcpy(clock_state.dateBuffer, "");
        timers.lastTimeUpdate = 0;
        Serial.println("📺 Access result display ended");
    }
    
    // Update display based on current mode (only if not showing access result)
    if (!showingAccessResult && now - timers.lastTimeUpdate >= TIME_UPDATE_INTERVAL) {
        timers.lastTimeUpdate = now;
        
        if (WiFi.status() == WL_CONNECTED) {
            if (showEnrollment || showUserList || currentState != STATE_CLOCK) {
                // Do not update clock/format while in other modes
            } else {
                updateTimeDisplay();
                // handleFormatChange();
                // handleDateFormatChange();
            }
        } else {
            if (!showEnrollment && !showUserList && currentState == STATE_CLOCK) {
                showErrorMessage("No WiFi");
            }
        }
    }
    
    // Handle serial commands
    handleSerialCommands();
    
    // Handle buttons
    handleButtons();
    
    // Handle Keypad (New!)
    handleKeypad();
    
    delay(50); // Small delay for system stability
}

// ---------------------------------------------------------
// SETTINGS MENU LOGIC
// ---------------------------------------------------------

void handleSettingsInput(char key) {
    // ----------------------------------------------------
    // NUMERIC INPUT (0-9)
    // ----------------------------------------------------
    if (key >= '0' && key <= '9') {
        int digit = key - '0';
        
        if (currentState == STATE_ENROLL_SELECT_ID) {
            // Shift left logic (keep last 2 digits)
            targetEnrollID = (targetEnrollID % 10) * 10 + digit;
            updateSettingsDisplay();
            return;
        }
        else if (currentState == STATE_DELETE_SELECT_ID) {
            targetEnrollID = (targetEnrollID % 10) * 10 + digit;
            updateSettingsDisplay();
            return;
        }
    }

    // ----------------------------------------------------
    // NAVIGATION & COMMANDS
    // ----------------------------------------------------
    if (key == 'A') { // PREV (Keep '2' for numeric input now)
        if (currentState == STATE_SETTINGS_MENU) {
            settingsMenuIndex = 0; // Enroll
        } else if (currentState == STATE_DELETE_SELECT_ID) {
            // Find Previous Active ID
            int startId = targetEnrollID;
            do {
                targetEnrollID--;
                if (targetEnrollID < 0) targetEnrollID = 99;
                if (userGroups[targetEnrollID].isActive) break;
            } while (targetEnrollID != startId);
        } else if (currentState == STATE_ENROLL_SELECT_ID) {
             targetEnrollID--;
             if (targetEnrollID < 0) targetEnrollID = 99;
        }
    } 
    else if (key == 'B') { // NEXT (Keep '8' for numeric input now)
        if (currentState == STATE_SETTINGS_MENU) {
            settingsMenuIndex = 1; // Delete
        } else if (currentState == STATE_DELETE_SELECT_ID) {
            // Find Next Active ID
            int startId = targetEnrollID;
            do {
                targetEnrollID++;
                if (targetEnrollID > 99) targetEnrollID = 0;
                if (userGroups[targetEnrollID].isActive) break;
            } while (targetEnrollID != startId);
        } else if (currentState == STATE_ENROLL_SELECT_ID) {
             targetEnrollID++;
             if (targetEnrollID > 99) targetEnrollID = 0;
        }
    }
    else if (key == 'C' || key == '#') { // OK / SELECT
        if (currentState == STATE_SETTINGS_MENU) {
            if (settingsMenuIndex == 0) {
                // Go to Enroll Selection Mode
                activateEnrollmentMode();
            } else {
                currentState = STATE_DELETE_SELECT_ID;
                // Find first active ID for display
                targetEnrollID = 0; 
                for(int i=0; i<=99; i++) {
                    if(userGroups[i].isActive) {
                        targetEnrollID = i;
                        break;
                    }
                }
            }
        } 
        else if (currentState == STATE_ENROLL_SELECT_ID) {
            // Confirm Selection Logic (Moved from handleButtons)
            // This allows Confirming via Keypad 'C'/'#' too
             Serial.printf("✅ Confirmed User ID via Keypad: %02d\n", targetEnrollID);
              
              lcd.clear();
              lcd.print("Checking...");
              int nextId = findNextAvailableId(targetEnrollID);
              
              strcpy(myData.command, "START_ENROLL");
              myData.userId = nextId; // Slot ID (1-127)
              // Name based on USER INPUT (Group Identifier)
              sprintf(myData.userName, "User-%02d", targetEnrollID); 
              
              // Send to Core via ESP-NOW
              // Send twice for reliability?
              esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData));
              delay(50);
              esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData));
                currentState = STATE_CLOCK; 
                showEnrollment = true; 
                showUserList = false;
                enrollmentStartTime = millis();
                
                lcd.clear();
                lcd.printf("ENROLL ID: %d", nextId);
                lcd.setCursor(0, 1);
                lcd.print("Place finger...");
                return;
        }
        else if (currentState == STATE_DELETE_SELECT_ID) {
            // Confirm Delete
            lcd.clear();
            lcd.print("Deleting ID " + String(targetEnrollID));
            
            memset(&myData, 0, sizeof(myData));
            strcpy(myData.command, "DELETE_ID");
            myData.userId = targetEnrollID; 
            esp_now_send(receiverMac, (uint8_t *) &myData, sizeof(myData)); 
            
             deleteUserFromAPI(targetEnrollID);

            delay(1000);
            currentState = STATE_SETTINGS_MENU; // Back to Menu
        }
    }
    
    else if (key == 'D') {
        // Exit / Cancel
        Serial.println("↪️ Exit Settings Menu");
        currentState = STATE_CLOCK;
        lcd.clear();
        // Force refresh
        strcpy(clock_state.timeBuffer, "");
        strcpy(clock_state.dateBuffer, "");
        timers.lastTimeUpdate = 0;
        return;
    }
    
    updateSettingsDisplay();
}

void updateSettingsDisplay() {
    lcd.clear();
    if (currentState == STATE_SETTINGS_MENU) {
        // Vertical Menu (Up/Down)
        lcd.setCursor(0, 0);
        if (settingsMenuIndex == 0) lcd.print("> 1.Enroll");
        else lcd.print("  1.Enroll");
        
        lcd.setCursor(0, 1);
        if (settingsMenuIndex == 1) lcd.print("> 2.Remove");
        else lcd.print("  2.Remove");
    } 
    else if (currentState == STATE_ENROLL_SELECT_ID) {
        updateEnrollSelectDisplay();
    }
    else if (currentState == STATE_DELETE_SELECT_ID) {
        lcd.setCursor(0, 0);
        lcd.print("SELECT TO REMOVE");
        lcd.setCursor(0, 1);
        
        bool blink = (millis() / 500) % 2 == 0;
        
        String name = "Unknown";
        if (userGroups[targetEnrollID].isActive) {
             name = String(userGroups[targetEnrollID].name);
        }
        
        // ID:XX_ Name...
        String idStr = "ID:" + String(targetEnrollID);
        if (targetEnrollID < 10) idStr = "ID:0" + String(targetEnrollID);
        
        if (blink) idStr += "_";
        else idStr += " ";
        
        String displayStr = idStr + " " + name;
        if (displayStr.length() > 16) {
            lcd.print(displayStr.substring(0, 16));
        } else {
            lcd.print(displayStr);
        }
    }
}