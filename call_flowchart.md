# Call System Flowchart

## 1. Manual Call (กดรหัส 00-99)

```mermaid
flowchart TD
    Start([Start]) -->|From Clock Screen| InputMode{Press * or #}
    InputMode -->|Yes| EnterMode[State: Call Input]
    InputMode -->|No| Clock[Clock Screen]
    
    EnterMode -->|Type Digits| InputID(Input User ID: 0-99)
    InputID -->|Press A-D| CheckOnline{User Online?}
    
    CheckOnline -->|No| ShowOffline[Show: User Offline]
    ShowOffline --> EnterMode
    
    CheckOnline -->|Yes| SendCall[API: POST /users/call]
    SendCall -->|Success| ESPNow[Send ESP-NOW: CALL]
    SendCall -->|Fail| ShowError[Show: Error]
    
    ESPNow --> CoreBuzzer[Core: Buzzer Pattern]
    CoreBuzzer --> End([End])
    
    ShowError --> End
```

## 2. Quick Call (เลือกจาก List)

```mermaid
flowchart TD
    Start([Start]) -->|Clock Screen| CheckList{User List Active?}
    CheckList -->|No| Clock[Clock Screen]
    CheckList -->|Yes| PressKey{Press A-D?}
    
    PressKey -->|Yes| GetID[Get Current User ID]
    GetID --> SendCall[API: POST /users/call]
    
    SendCall -->|Success| ESPNow[Send ESP-NOW: CALL]
    SendCall -->|Fail| ShowError[Show: Error]
    
    ESPNow --> CoreBuzzer[Core: Buzzer S-L-S-L-S]
    CoreBuzzer --> End([End])
```

## 3. Core Buzzer Pattern

```mermaid
sequenceDiagram
    participant Remote
    participant Core
    
    Remote->>Core: CALL (ESP-NOW)
    Note right of Core: Pattern: S-L-S-L-S
    Core->>Core: Beep Short (150ms)
    Core->>Core: Pause (200ms)
    Core->>Core: Beep Long (450ms)
    Core->>Core: Pause (200ms)
    Core->>Core: Beep Short (150ms)
    Core->>Core: Pause (200ms)
    Core->>Core: Beep Long (450ms)
    Core->>Core: Beep Short (150ms)
```
