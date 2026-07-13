```mermaid
flowchart TD
    %% Define Styles
    classDef plain fill:#fff,stroke:#000,stroke-width:1px,color:#000;
    classDef highlight fill:#f9f9f9,stroke:#000,stroke-width:2px,color:#000;
    classDef cloud fill:#eef,stroke:#33f,stroke-width:1px,color:#000;
    classDef device fill:#efe,stroke:#393,stroke-width:1px,color:#000;
    classDef db fill:#eee,stroke:#999,stroke-width:1px,color:#000;

    %% Components
    User["User"]
    
    subgraph "Local Network (ESP-NOW)"
        Remote["Remote Device<br/>(ESP32 + LCD)"]
        Core["Core Device<br/>(ESP32 + Sensors)"]
    end

    subgraph "Cloud Services"
        API["Cloud API Server<br/>(Node.js)"]
        DB[("Database<br/>PostgreSQL")]
        Line["LINE Notify"]
        Sheets["Google Sheets"]
    end

    %% Connections with Labels
    User -->|Press Buttons| Remote
    
    Remote <-->|ESP-NOW| Core

    Remote -->|WiFi / HTTP| API
    Core -->|WiFi / HTTP| API

    API <-->|SQL| DB
    API -->|HTTPS| Line
    Core -->|HTTPS| Sheets

    %% Styling
    class User plain
    class Remote,Core device
    class API cloud
    class DB,Sheets,Line db
```
