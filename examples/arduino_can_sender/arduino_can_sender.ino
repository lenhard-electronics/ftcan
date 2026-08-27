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

const int MCP_INT_PIN = 9;  // D9 (Adjacent to D10, or -1 for polling mode)
const int MCP_CS_PIN  = 10; // D10 (Hardware SPI SS / CS)

void setup()
{
    Serial.begin(57600);
    while (!Serial);

    Serial.println("lhe-ftcan Arduino Sender Starting...");

    if (lhe_ftcan::begin(MCP_CS_PIN, MCP_INT_PIN, lhe_ftcan::can_speed::speed_83k3, lhe_ftcan::can_clock::clock_8mhz))
    {
        Serial.println("MCP2515 Initialized Successfully!");
    }
    else
    {
        Serial.println("MCP2515 Initialization Failed!");
        while (1) { delay(1000); }
    }
}

void loop()
{
    static uint32_t counter = 0;

    // Construct CAN message
    uint8_t tx_buf[sizeof(can_message) + 8];
    can_message& msg = *(can_message*)tx_buf;

    msg.id.raw = 0;
    msg.id.bits.std_id = 0x01B2;
    msg.id.bits.is_extended = 0;
    msg.dlc = 4;

    uint8_t* data = (uint8_t*)msg.get_data();
    data[0] = (counter >> 24) & 0xFF;
    data[1] = (counter >> 16) & 0xFF;
    data[2] = (counter >> 8) & 0xFF;
    data[3] = counter & 0xFF;

    if (lhe_ftcan::send_message(msg))
    {
        Serial.print("Sent CAN frame 0x01B2 counter: ");
        Serial.println(counter);
        counter++;
    }
    else
    {
        Serial.println("TX Failed (MCP2515 buffer busy)");
    }

    delay(1000);
}
