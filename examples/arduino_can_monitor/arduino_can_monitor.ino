#include <Arduino.h>
#include <SPI.h>
#include <lhe_ftcan.h>

/**
 * Pin Lineup for Lenhard Electronics (LHE) Fault-Tolerant CAN Module "LHE_FTCAN"
 * on Arduino Uno / Nano (Adjacent Consecutive Digital Header Pins D9-D13 & GND):
 * 
 *  LHE_FTCAN Module Pin | Arduino Uno / Nano Pin | Description
 * ----------------------+------------------------+-----------------------------------
 *  INT (J3 Pin 1)       | D9                     | Interrupt / Status Pin (Adjacent to D10)
 *  SCK (J3 Pin 2)       | D13                    | Hardware SPI Clock
 *  SI  (J3 Pin 3)       | D11                    | Hardware SPI MOSI (Master Out Slave In)
 *  SO  (J3 Pin 4)       | D12                    | Hardware SPI MISO (Master In Slave Out)
 *  CS  (J3 Pin 5)       | D10                    | Hardware SPI Chip Select (SS)
 *  VCC (J3 Pin 6)       | 5V                     | 5V DC Power Supply Input
 *  GND (J3 Pin 7)       | GND                    | System Ground Reference (Next to D13)
 * 
 *  CAN Header (J2):
 *  CAN_H (Pin 1) -> Fault-Tolerant CAN High
 *  CAN_L (Pin 2) -> Fault-Tolerant CAN Low
 * 
 *  Transceiver Power & Vehicle Ground Header (J1) (Mandatory for TJA1055 operation):
 *  GND (Pin 1) -> Car Ground / Vehicle Chassis GND
 *  BAT (Pin 2) -> 12V Battery / Vehicle VBAT Rail (Powers TJA1055 BAT pin)
 */

// Adjacent pin configuration for Arduino Uno / Nano (D9-D13 row)
const int MCP_INT_PIN = 9;  // D9 (Adjacent to D10, or -1 for polling mode)
const int MCP_CS_PIN  = 10; // D10 (Hardware SPI SS / CS)

void setup()
{
    Serial.begin(57600);
    while (!Serial);

    Serial.println("lhe-ftcan Arduino Monitor Starting...");

    // Initialize MCP2515 at 83.333 kbps with 8 MHz Crystal
    if (lhe_ftcan::begin(MCP_CS_PIN, MCP_INT_PIN, lhe_ftcan::can_speed::speed_83k3, lhe_ftcan::can_clock::clock_8mhz))
    {
        Serial.println("MCP2515 Initialized Successfully!");
    }
    else
    {
        Serial.println("MCP2515 Initialization Failed! Check wiring and crystal.");
        while (1) { delay(1000); }
    }
}

void loop()
{
    uint8_t rx_msg_buf[sizeof(can_message) + 8];
    can_message& current_msg = *(can_message*)rx_msg_buf;

    // Check for received frames (50ms timeout)
    if (lhe_ftcan::receive_message(current_msg, 50))
    {
        Serial.print("ID 0x");
        if (current_msg.get_id() < 0x10) Serial.print("000");
        else if (current_msg.get_id() < 0x100) Serial.print("00");
        else if (current_msg.get_id() < 0x1000) Serial.print("0");
        Serial.print(current_msg.get_id(), HEX);

        Serial.print(current_msg.id.bits.is_extended ? " [EXT]" : " [STD]");
        Serial.print(" DLC: ");
        Serial.print(current_msg.get_data_length());
        Serial.print(" DATA:");

        const uint8_t* msg_data = current_msg.get_data();
        for (int i = 0; i < current_msg.get_data_length(); i++)
        {
            Serial.print(" ");
            if (msg_data[i] < 0x10) Serial.print("0");
            Serial.print(msg_data[i], HEX);
        }
        Serial.println();
    }

    // Periodic bus error check and auto-recovery (every 2000 ms)
    static unsigned long last_check = 0;
    if (millis() - last_check >= 2000)
    {
        last_check = millis();
        uint8_t canintf = 0, eflg = 0;
        lhe_ftcan::bus_recovery_status status = lhe_ftcan::check_bus_error_and_recover(canintf, eflg);
        if (status == lhe_ftcan::bus_recovery_status::recovery_successful)
        {
            Serial.println("Bus error detected: auto-recovery succeeded!");
        }
        else if (status == lhe_ftcan::bus_recovery_status::recovery_failed)
        {
            Serial.println("Bus error detected: auto-recovery FAILED!");
        }
    }
}
