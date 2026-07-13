# 🔐 Fingerprint Admin Dashboard

Web-based admin dashboard for AS608 fingerprint scanner management system built with Nuxt.js and MongoDB.

## Features

### 📊 Dashboard
- Real-time statistics (total users, access logs, granted/denied)
- 7-day access chart
- Recent access logs
- Auto-refresh every 30 seconds

### 👥 User Management
- Add/Edit/Delete users
- Link fingerprint ID to user profile
- Search and filter users
- User roles (admin, user, guest)
- User status (active, inactive, suspended)

### 📋 Access Logs
- View all fingerprint scan logs
- Filter by status (granted/denied)
- Filter by fingerprint ID
- Real-time updates
- Pagination

### 🔌 API Endpoints

#### Users
- `GET /api/users` - List all users (with pagination & search)
- `POST /api/users` - Create new user
- `GET /api/users/:id` - Get user by ID
- `PUT /api/users/:id` - Update user
- `DELETE /api/users/:id` - Delete user

#### Logs
- `GET /api/logs` - List access logs (with filters)
- `POST /api/logs` - Create new log entry

#### Stats
- `GET /api/stats/dashboard` - Get dashboard statistics

## Installation

### 1. Install Dependencies
```bash
cd web-service
npm install
```

### 2. Setup MongoDB
Make sure MongoDB is running on your system:
```bash
# macOS (with Homebrew)
brew services start mongodb-community

# Or use Docker
docker run -d -p 27017:27017 --name mongodb mongo:latest
```

### 3. Configure Environment
```bash
cp .env.example .env
```

Edit `.env`:
```
MONGODB_URI=mongodb://localhost:27017/fingerprint
API_BASE=/api
```

### 4. Run Development Server
```bash
npm run dev
```

Open http://localhost:3000

## Production Build

```bash
npm run build
npm run preview
```

## 🚀 Deployment

### ✅ Successfully Deployed on Render.com
**Live URL:** https://projecty4-server.onrender.com

### 📋 Setup Instructions
1. **MongoDB Setup:** See [MONGODB_SETUP.md](./MONGODB_SETUP.md)
2. **Full Deployment Guide:** See [DEPLOY_INSTRUCTIONS.md](./DEPLOY_INSTRUCTIONS.md)

### 🔧 Environment Variables (Required)
```
NODE_ENV=production
MONGODB_URI=mongodb+srv://username:password@cluster.mongodb.net/fingerprint
API_BASE=/api
```

### 🧪 Test API
```bash
# Run test script
./test-api.sh

# Or test manually
curl https://projecty4-server.onrender.com/api/health
curl https://projecty4-server.onrender.com/api/stats/dashboard
```

## ESP32 Integration

### Send Access Log from ESP32
```cpp
#include <HTTPClient.h>

void sendAccessLog(int fingerprintId, String status, int confidence) {
  HTTPClient http;
  http.begin("http://your-server:3000/api/logs");
  http.addHeader("Content-Type", "application/json");
  
  String payload = "{";
  payload += "\"fingerprintId\":" + String(fingerprintId) + ",";
  payload += "\"status\":\"" + status + "\",";
  payload += "\"confidence\":" + String(confidence) + ",";
  payload += "\"deviceId\":\"ESP32-001\"";
  payload += "}";
  
  int httpCode = http.POST(payload);
  
  if (httpCode == 200) {
    Serial.println("✅ Log sent successfully");
  } else {
    Serial.println("❌ Error sending log");
  }
  
  http.end();
}

// Usage
if (fingerprintMatch) {
  sendAccessLog(fingerprintId, "granted", confidence);
} else {
  sendAccessLog(-1, "denied", 0);
}
```

## API Usage Examples

### Create User
```bash
curl -X POST http://localhost:3000/api/users \
  -H "Content-Type: application/json" \
  -d '{
    "fingerprintId": 1,
    "name": "John Doe",
    "email": "john@example.com",
    "role": "user",
    "status": "active"
  }'
```

### Get Users
```bash
curl http://localhost:3000/api/users?page=1&limit=10&search=john
```

### Create Access Log
```bash
curl -X POST http://localhost:3000/api/logs \
  -H "Content-Type: application/json" \
  -d '{
    "fingerprintId": 1,
    "status": "granted",
    "confidence": 95,
    "deviceId": "ESP32-001"
  }'
```

### Get Dashboard Stats
```bash
curl http://localhost:3000/api/stats/dashboard
```

## Database Schema

### User
```javascript
{
  fingerprintId: Number (1-127, unique),
  name: String (required),
  email: String,
  phone: String,
  role: String (admin/user/guest),
  status: String (active/inactive/suspended),
  enrolledAt: Date,
  lastAccess: Date,
  createdAt: Date,
  updatedAt: Date
}
```

### AccessLog
```javascript
{
  fingerprintId: Number,
  userId: ObjectId (ref: User),
  status: String (granted/denied/unknown),
  confidence: Number,
  deviceId: String,
  timestamp: Date,
  createdAt: Date,
  updatedAt: Date
}
```

## Tech Stack

- **Framework**: Nuxt.js 3
- **Database**: MongoDB + Mongoose
- **UI**: Tailwind CSS + Nuxt UI
- **Charts**: Chart.js + vue-chartjs
- **API**: Nitro (built-in Nuxt server)

## License

MIT
