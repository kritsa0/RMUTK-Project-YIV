```mermaid
graph TD
    Start([Start]) --> ScanFinger[Scan Fingerprint]
    ScanFinger --> CheckMatch{Match?}
    CheckMatch -- Yes --> OpenDoor[Open Door]
    CheckMatch -- No --> Denied[Access Denied]
    OpenDoor --> LogAccess[Log to Google Sheet]
    LogAccess --> SendStatus[Send Status to Remote]
    SendStatus --> ShowLCD[Show Result on LCD]
    Denied --> ShowLCD
    ShowLCD --> End([End])
```
