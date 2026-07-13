```mermaid
flowchart TD
    Start([Start]) -->|Hold PREV+NEXT| Auth{Admin Check?}
    Auth -->|No| Clock[Clock Screen]
    Auth -->|Yes| Menu[Enroll Menu]
    
    Menu -->|Select ID| SelectID(User ID: 00-99)
    SelectID -->|Confirm| FindSlot[Find Empty Slot]
    FindSlot -->|Send Command| CoreStart[Core: Start Enroll]
    
    CoreStart --> Scan1[Scan Finger 1]
    Scan1 -->|Success| Beep1[Beep 2x]
    Scan1 -->|Fail| Error[Show Error]
    
    Beep1 --> Remove[Remove Finger]
    Remove --> Scan2[Scan Finger 2]
    
    Scan2 -->|Success| CreateModel[Create Model]
    CreateModel -->|Match?| Save[Save & Sync]
    CreateModel -->|No Match| Error
    
    Save -->|Upload| Cloud[Cloud API]
    Save -->|Send Status| RemoteSuccess[Remote: Success]
    
    RemoteSuccess --> End([End])
    Error --> End
```
