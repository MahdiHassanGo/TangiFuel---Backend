# TangiFuel - RFID-Based Fuel Dispensing System

TangiFuel is a complete RFID-based fuel dispensing system that combines hardware (ESP32 microcontroller) with a backend API (Node.js + MongoDB) to create a secure, automated fuel station. Users scan RFID cards to authenticate, check balances, and dispense fuel with real-time balance deduction.

## Features

- **RFID Authentication**: Secure user authentication using RFID cards
- **Balance Management**: Real-time balance checking and deduction
- **Fuel Limits**: Configurable maximum fuel limits per user
- **Transaction Logging**: Complete transaction history with timestamps
- **Admin Panel**: Web interface for user management and recharges
- **Hardware Integration**: ESP32 with LCD display, buzzer, and pump control
- **Wi-Fi Connectivity**: Seamless communication between hardware and backend
- **Error Handling**: Comprehensive error handling for various failure scenarios

## Architecture

### Backend (Node.js + Express + MongoDB)
- RESTful API for user management, transactions, and hardware communication
- MongoDB for data persistence
- CORS enabled for cross-origin requests
- Environment-based configuration

### Hardware (ESP32)
- RFID card reader (MFRC522)
- 16x2 LCD display for user feedback
- Buzzer for audio feedback
- Relay control for fuel pump
- Wi-Fi connectivity for backend communication

## Prerequisites

### Backend
- Node.js (v14 or higher)
- MongoDB (local or cloud instance)
- npm or yarn

### Hardware
- ESP32 development board
- MFRC522 RFID module
- 16x2 LCD with I2C interface
- Buzzer
- Relay module for pump control
- Arduino IDE with ESP32 board support

## Installation

### Backend Setup

1. Clone or download the backend code
2. Install dependencies:
   ```bash
   npm install
   ```

3. Create a `.env` file in the backend directory:
   ```
   MONGO_URI=mongodb://localhost:27017/tangifuel
   PORT=5000
   ```

4. Start MongoDB service

5. Run the backend:
   ```bash
   # Development mode
   npm run dev

   # Production mode
   npm start
   ```

### Hardware Setup

1. Install Arduino IDE and ESP32 board support
2. Install required libraries:
   - WiFi
   - HTTPClient
   - SPI
   - MFRC522
   - Wire
   - LiquidCrystal_I2C

3. Update Wi-Fi credentials in `Esp32.ino`:
   ```cpp
   const char* WIFI_SSID = "Your_WiFi_Name";
   const char* WIFI_PASSWORD = "Your_WiFi_Password";
   ```

4. Update backend URL with your laptop's Wi-Fi IP address:
   ```cpp
   String BACKEND_BASE_URL = "http://192.168.1.100:5000";
   ```

5. Wire the hardware according to the pin definitions in the code
6. Upload the sketch to ESP32

## Usage

### Initial Setup

1. Start the backend server
2. Seed initial data by calling:
   ```bash
   curl -X POST http://localhost:5000/api/seed
   ```

### User Flow

1. User scans RFID card on ESP32 device
2. System authenticates user with backend
3. If authorized, fuel dispensing begins
4. Real-time fuel counter updates on LCD
5. Transaction posted to backend with balance deduction
6. User feedback via LCD and buzzer

### Admin Operations

Use the API endpoints to manage users and view transactions:

- Get all users: `GET /api/users`
- Create user: `POST /api/users`
- Recharge user: `PATCH /api/users/:uid/recharge`
- Get transactions: `GET /api/transactions`

## API Endpoints

### Health Check
- `GET /api/health` - Server health status

### Users
- `GET /api/users` - List all users
- `GET /api/users/by-uid/:uid` - Get user by UID
- `POST /api/users` - Create new user
- `PATCH /api/users/:uid/recharge` - Recharge user balance

### Transactions
- `GET /api/transactions` - List transactions (with optional UID filter)

### Hardware Integration
- `GET /api/hardware/auth/:uid` - Authenticate user for hardware
- `POST /api/hardware/transaction` - Record hardware transaction

## Hardware Pin Configuration

```cpp
// RFID pins
#define RFID_SS_PIN   5
#define RFID_RST_PIN  27

// SPI pins
#define RFID_SCK_PIN   18
#define RFID_MISO_PIN  19
#define RFID_MOSI_PIN  23

// I2C LCD pins
#define LCD_SDA_PIN 21
#define LCD_SCL_PIN 22

// Buzzer and relay
#define BUZZER_PIN 25
#define PUMP_RELAY_PIN 26
```

## Database Schema

### User
- `uid`: String (RFID card ID)
- `name`: String
- `role`: String (user/admin)
- `balance`: Number
- `maxAllowedLiters`: Number
- `pricePerLiter`: Number
- `status`: String (active/blocked)

### Transaction
- `uid`: String
- `userName`: String
- `type`: String (fuel/recharge/invalid/denied)
- `fuelDispensed`: Number
- `cost`: Number
- `rechargeAmount`: Number
- `balanceBefore`: Number
- `balanceAfter`: Number
- `status`: String
- `source`: String (hardware/web-admin)

## Troubleshooting

### Backend Issues
- Ensure MongoDB is running
- Check `.env` file configuration
- Verify PORT is not in use
- Check firewall settings for ESP32 access

### Hardware Issues
- Verify Wi-Fi credentials and network
- Ensure backend IP address is correct and accessible
- Check hardware connections and pin assignments
- Verify RFID card format (hexadecimal UID)

### Common Errors
- "Backend NOT reachable": Check IP address and firewall
- "WiFi connection failed": Verify 2.4GHz network and credentials
- "Access Denied": Check user status and balance

## Security Considerations

- RFID UIDs are stored in plain text (consider encryption for production)
- No authentication on admin endpoints (add JWT/auth middleware)
- Wi-Fi communication is unencrypted (consider HTTPS for production)
- Hardware has no secure boot or firmware updates

## Contributing

1. Fork the repository
2. Create a feature branch
3. Make your changes
4. Test thoroughly (both backend and hardware)
5. Submit a pull request

## License

This project is open source. Please check individual component licenses.

## Support

For issues and questions:
1. Check the troubleshooting section
2. Verify all prerequisites are met
3. Test with the health endpoint: `GET /api/health`
4. Check ESP32 serial output for debugging information</content>
<filePath>/Users/asif/Downloads/tangifuel_full_stack/backend/README.md