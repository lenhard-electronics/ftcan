# lhe-ftcan

[![PlatformIO Registry](https://img.shields.io/badge/PlatformIO-lhe--ftcan-orange.svg)](https://platformio.org/)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![Framework](https://img.shields.io/badge/Framework-Arduino-blue.svg)](https://www.arduino.cc/)
[![Hardware](https://img.shields.io/badge/Hardware-Lenhard%20Electronics%20LHE__FTCAN-blueviolet.svg)](#hardware-overview--specifications)

**lhe-ftcan** is the official Arduino and ESP32 driver library for the [**Lenhard Electronics (LHE) Fault-Tolerant CAN Module "LHE_FTCAN"**](https://www.lenhard-electronics.dynv6.net/products/lhe-ftcan.html).

It provides a high-performance, fault-tolerant CAN (ISO 11898-3 / SAE J2411) communication stack for **Microchip MCP2515** CAN controllers paired with **NXP TJA1055T** transceivers over SPI.

![Lenhard Electronics Fault-Tolerant CAN Module LHE_FTCAN](preview.png)

---

## Hardware Overview & Specifications

This library is engineered specifically for the **Lenhard Electronics (LHE) Fault-Tolerant CAN Module "LHE_FTCAN"**:

- **CAN Controller**: Microchip MCP2515 (Stand-alone CAN 2.0B controller with SPI interface up to 10 MHz).
- **CAN Transceiver**: NXP TJA1055T (Enhanced fault-tolerant low-speed CAN physical layer).
- **Onboard Clock**: 8.000 MHz Crystal Oscillator (`clock_8mhz` default).
- **Physical Layer**: ISO 11898-3 low-speed CAN with automatic single-wire fallback under bus faults (wire breaks, shorts to ground or VCC).
- **Operating Voltage**: 5.0V DC (Logic & MCP2515) + 5.0V–27.0V (Mandatory TJA1055 `BAT` pin supply via 12V vehicle battery rail & Car Ground).
- **Hardware Availability**: Hardware modules are manufactured by **Lenhard Electronics (Hans Lenhard)**. For inquiries, purchasing, and documentation, please visit [Lenhard Electronics](https://www.lenhard-electronics.dynv6.net/) or check the [GitHub repository](https://github.com/lenhard-electronics/ftcan).

---

## Hardware Pinout & Wiring

The **LHE_FTCAN** module exposes its SPI control, power, and CAN bus lines through clearly labeled headers. The main 7-pin header (**J3**) is arranged sequentially for easy side-by-side jumper/ribbon connection:

### Main SPI & Power Header (J3)

| J3 Physical Pin | Module Pin Label | Signal Type | Description | Arduino Uno / Nano (Adjacent Block) | ESP32 (Consecutive Block) |
| :---: | :---: | :---: | :--- | :--- | :--- |
| **Pin 1** | `INT` | Output | MCP2515 Interrupt / Ready | `D9` (Adjacent to D10) | `GPIO 10` |
| **Pin 2** | `SCK` | Input | SPI Clock | `D13` (Hardware SCK) | `GPIO 11` |
| **Pin 3** | `SI` (MOSI) | Input | SPI Master-In (MCP2515 SI) | `D11` (Hardware MOSI) | `GPIO 12` |
| **Pin 4** | `SO` (MISO) | Output | SPI Master-Out (MCP2515 SO) | `D12` (Hardware MISO) | `GPIO 13` |
| **Pin 5** | `CS` | Input | SPI Chip Select (Active Low) | `D10` (Hardware SS / CS) | `GPIO 14` |
| **Pin 6** | `VCC` | Power | 5V DC Supply Input | `5V` | `5V` / `VIN` |
| **Pin 7** | `GND` | Power | System Ground Reference | `GND` (Directly next to D13) | `GND` |

### CAN Bus Header (J2)

| J2 Physical Pin | Module Pin Label | Signal Type | Description | Connection |
| :---: | :---: | :---: | :--- | :--- |
| **Pin 1** | `CAN_H` | I/O | Fault-Tolerant CAN High Bus | Vehicle / System CAN_H |
| **Pin 2** | `CAN_L` | I/O | Fault-Tolerant CAN Low Bus | Vehicle / System CAN_L |

### Transceiver Power & Vehicle Ground Header (J1) (Mandatory)

| J1 Physical Pin | Module Pin Label | Signal Type | Description | Connection |
| :---: | :---: | :---: | :--- | :--- |
| **Pin 1** | `GND` | Power | Vehicle Ground Reference (Mandatory) | Car Ground / Vehicle Chassis GND |
| **Pin 2** | `BAT` | Power | TJA1055 Transceiver VBAT Pin Supply (Mandatory) | 12V Battery / Vehicle Power Rail |

> [!IMPORTANT]
> **Crucial Power & Grounding Requirement**:
> The 12V supply is **not** an optional auxiliary input. The module **must** supply the `BAT` pin of the NXP TJA1055 transceiver (typically via the 12V vehicle battery rail, 5V–27V) and **must** share a common ground reference with the vehicle (`GND` connected to Car Ground / Chassis GND) in order for the Fault-Tolerant CAN physical layer (internal biasing, RTL/RTH termination networks, and transceiver circuitry) to function.

---

## Key Features

- **Dual Platform Support**:
  - **ESP32**: Multicore FreeRTOS architecture with a dedicated worker task pinned to **Core 0**, direct ISR task notifications, thread-safe SPI mutex locks, and an RTOS ring queue.
  - **Standard Arduino (AVR, SAMD, RP2040, etc.)**: Hardware SPI, non-blocking receive buffer with configurable timeout, interrupt-driven or polling mode.
- **Pre-Configured Bit Timings**:
  - `speed_50k` (50 kbps)
  - `speed_83k3` (83.333 kbps - standard automotive fault-tolerant default)
  - `speed_100k` (100 kbps)
  - `speed_125k` (125 kbps)
- **Supported Crystal Frequencies**:
  - `clock_8mhz` (8 MHz - matches the LHE_FTCAN onboard crystal)
  - `clock_12mhz` (12 MHz)
  - `clock_16mhz` (16 MHz)
- **Full CAN Frame Support**:
  - Standard 11-bit IDs and Extended 29-bit IDs.
  - Payload lengths from 0 to 8 bytes.
- **Operating Modes**:
  - `can_mode::normal` (default): Active node—receives frames, sends ACK bits, and allows transmitting.
  - `can_mode::listen_only`: Passive/silent bus sniffing—receives frames without sending ACK bits, error frames, or transmitting.
- **Hardware ID Filtering & Masking**: Configurable hardware acceptance filtering on RXB0.
- **Auto-Recovery & Diagnostics**: Register inspection (`CANINTF`, `EFLG`) with automated bus error detection and software re-initialization.

---

## Installation

### PlatformIO
Add `lhe-ftcan` to your `platformio.ini`:
```ini
lib_deps =
    lhe-ftcan
```
Or reference the Git repository directly:
```ini
lib_deps =
    https://github.com/lenhard-electronics/ftcan.git
```

### Arduino IDE
1. Download this repository as a `.zip` or clone it into your Arduino `libraries/` directory:
   ```bash
   cd ~/Arduino/libraries/
   git clone https://github.com/lenhard-electronics/ftcan.git
   ```
2. Restart Arduino IDE and include `#include <lhe_ftcan.h>` in your sketch.

---

## Quick Start

### 1. Arduino Monitor (Uno, Nano, Mega, etc.)

```cpp
#include <Arduino.h>
#include <SPI.h>
#include <lhe_ftcan.h>

const int MCP_INT_PIN = 9;  // D9 (Adjacent to D10, or -1 for polling mode)
const int MCP_CS_PIN  = 10; // D10 (Hardware SPI SS / CS)

void setup()
{
    Serial.begin(57600);
    while (!Serial);

    // Initialize MCP2515 at 83.333 kbps with 8 MHz crystal (LHE_FTCAN default)
    if (lhe_ftcan::begin(MCP_CS_PIN, MCP_INT_PIN, lhe_ftcan::can_speed::speed_83k3, lhe_ftcan::can_clock::clock_8mhz))
    {
        Serial.println("LHE_FTCAN Module Initialized Successfully!");
    }
    else
    {
        Serial.println("LHE_FTCAN Initialization Failed! Check wiring and crystal.");
        while (1) { delay(1000); }
    }
}

void loop()
{
    uint8_t rx_buf[sizeof(can_message) + 8];
    can_message& msg = *(can_message*)rx_buf;

    // Receive message with 50ms timeout
    if (lhe_ftcan::receive_message(msg, 50))
    {
        Serial.print("ID: 0x");
        Serial.print(msg.get_id(), HEX);
        Serial.print(msg.id.bits.is_extended ? " [EXT]" : " [STD]");
        Serial.print(" DLC: ");
        Serial.print(msg.get_data_length());
        Serial.print(" Data:");

        const uint8_t* data = msg.get_data();
        for (int i = 0; i < msg.get_data_length(); i++)
        {
            Serial.print(" ");
            if (data[i] < 0x10) Serial.print("0");
            Serial.print(data[i], HEX);
        }
        Serial.println();
    }
}
```

---

### 2. ESP32 (Custom SPI Pinout & Multicore FreeRTOS Task)

```cpp
#include <Arduino.h>
#include <lhe_ftcan.h>

// Custom GPIO mapping for ESP32
const int MCP_INT_PIN  = 10;
const int MCP_SCK_PIN  = 11;
const int MCP_MOSI_PIN = 12;
const int MCP_MISO_PIN = 13;
const int MCP_CS_PIN   = 14;

void setup()
{
    Serial.begin(57600);

    // Initializes custom SPI bus and spawns Core 0 receiver task
    if (lhe_ftcan::begin(MCP_CS_PIN, MCP_INT_PIN, MCP_SCK_PIN, MCP_MISO_PIN, MCP_MOSI_PIN, 
                         lhe_ftcan::can_speed::speed_83k3, lhe_ftcan::can_clock::clock_8mhz))
    {
        Serial.println("LHE_FTCAN ESP32 Driver running on Core 0!");
    }
    else
    {
        Serial.println("LHE_FTCAN Init Failed!");
        while (1) { delay(1000); }
    }
}

void loop()
{
    uint8_t rx_buf[sizeof(can_message) + 8];
    can_message& msg = *(can_message*)rx_buf;

    // Dequeue frame from FreeRTOS queue (blocks up to 100ms)
    if (lhe_ftcan::receive_message(msg, 100))
    {
        Serial.printf("CAN ID 0x%04X [%s] DLC %d:", 
                      msg.get_id(), 
                      msg.id.bits.is_extended ? "EXT" : "STD", 
                      msg.get_data_length());
        
        const uint8_t* data = msg.get_data();
        for (int i = 0; i < msg.get_data_length(); i++)
        {
            Serial.printf(" %02X", data[i]);
        }
        Serial.println();
    }
}
```

---

### 3. Transmitting CAN Frames

```cpp
uint8_t tx_buf[sizeof(can_message) + 8];
can_message& msg = *(can_message*)tx_buf;

msg.id.raw = 0;
msg.id.bits.std_id = 0x01B2;
msg.id.bits.is_extended = 0;
msg.dlc = 4;

uint8_t* data = (uint8_t*)msg.get_data();
data[0] = 0xDE;
data[1] = 0xAD;
data[2] = 0xBE;
data[3] = 0xEF;

if (lhe_ftcan::send_message(msg))
{
    Serial.println("Message transmitted successfully!");
}
```

---

## API Reference

### Initialization
```cpp
// Universal / Standard Arduino:
bool lhe_ftcan::begin(int mcp_cs_pin, int mcp_int_pin = -1, 
                      can_speed speed = can_speed::speed_83k3, 
                      can_clock clock = can_clock::clock_8mhz,
                      can_mode mode = can_mode::normal);

// ESP32 with custom SPI pins:
bool lhe_ftcan::begin(int mcp_cs_pin, int mcp_int_pin, 
                      int sck_pin, int miso_pin, int mosi_pin, 
                      can_speed speed = can_speed::speed_83k3, 
                      can_clock clock = can_clock::clock_8mhz,
                      can_mode mode = can_mode::normal);
```

### Operating Mode
- `bool set_mode(can_mode mode)`: Switches the MCP2515 operating mode at runtime (`can_mode::normal` or `can_mode::listen_only`). Returns `false` if uninitialized, the SPI mutex times out, or mode verification via `CANSTAT` fails.
- `can_mode get_mode()`: Returns the currently active `can_mode`.

```cpp
// Start directly in silent Listen-Only Mode (never enters Normal Mode)
lhe_ftcan::begin(MCP_CS_PIN, MCP_INT_PIN,
                 lhe_ftcan::can_speed::speed_83k3,
                 lhe_ftcan::can_clock::clock_8mhz,
                 lhe_ftcan::can_mode::listen_only);

// Or switch at runtime
lhe_ftcan::set_mode(lhe_ftcan::can_mode::listen_only);
```

> **Note:** In `can_mode::listen_only`, the MCP2515 does not transmit ACK bits or error frames, and `send_message()` returns `false`. The selected mode is preserved across filter changes and `check_bus_error_and_recover()`. Because a silent node will not acknowledge frames, at least one other active node must be present on the bus to ACK them.

### Transmit & Receive
- `bool send_message(const can_message& msg)`: Queues a message for transmission on TXB0.
- `bool receive_message(can_message& msg, uint32_t timeout_ms = 0)`: Reads the next available message.

### Hardware Filtering
- `bool configure_standard_filter(uint16_t filter_id, uint16_t mask)`: Sets standard 11-bit ID acceptance filter and mask for RXB0.
- `bool disable_filter()`: Opens RXB0 to receive all valid frames.

### Diagnostics & Auto-Recovery
- `bus_recovery_status check_bus_error_and_recover(uint8_t& out_canintf, uint8_t& out_eflg)`: Inspects error status registers and performs a soft reset & register recovery if bus error states are detected.

---

## Examples

The library comes with ready-to-run examples in the [examples/](examples/) folder:
- **`arduino_can_monitor`**: Basic frame reception with auto-recovery check for Arduino Uno / Nano / Mega.
- **`arduino_can_sender`**: Periodic standard CAN frame transmitter.
- **`esp32_can_bridge`**: Multi-threaded FreeRTOS CAN receiver for ESP32.

---

## Purchasing & Inquiries

The **LHE_FTCAN** hardware module is designed and manufactured by **Lenhard Electronics (Hans Lenhard)**. To purchase hardware units, inquire about volume orders, or explore other projects, please visit our website at [lenhard-electronics.dynv6.net](https://www.lenhard-electronics.dynv6.net/) or get in touch via [GitHub](https://github.com/lenhard-electronics/ftcan).

---

## License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.
