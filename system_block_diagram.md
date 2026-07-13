```mermaid
flowchart TD
    %% ----------------------------------
    %% 1. Node Definitions
    %% ----------------------------------
    WS[Web Service]
    DB[(Database)]
    
    FP[Fingerprint Sensor]
    Core[ESP32 (Core)]
    Remote[ESP32 (Remote)]
    
    LCD[LCD Display]
    Btn[Button]
    
    Buzz[Buzzer]
    Sheet[Google Sheets]
    Line[LINE Notify]

    %% ----------------------------------
    %% 2. Structure & Layout
    %% ----------------------------------
    
    %% Top Tier: Web Service & Database
    WS <--> DB

    %% Middle Tier: Core & Peripherals
    FP <--> Core
    Core <--> Remote
    
    %% Right Side: Remote Peripherals
    Remote --> LCD
    Remote <-- Btn
    Remote --> Line

    %% Connections from Top to Middle
    WS <--> Core
    WS <--> Remote

    %% Bottom Tier: Core Peripherals
    Core --> Buzz
    Core --> Sheet

    %% ----------------------------------
    %% 3. Styling (Simple Box Style)
    %% ----------------------------------
    classDef box fill:#fff,stroke:#000,stroke-width:1px,color:#000
    classDef highlight fill:#f9f9f9,stroke:#000,stroke-width:2px,color:#000

    class WS,DB,FP,Core,Remote,LCD,Btn,Buzz,Sheet,Line box
    class Core,Remote highlight
```
