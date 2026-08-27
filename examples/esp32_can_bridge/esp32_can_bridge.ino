#include <Arduino.h>
#include <lhe_ftcan.h>

/**
 * Pin Lineup for Lenhard Electronics (LHE) Fault-Tolerant CAN Module "LHE_FTCAN"
 * (Pins listed in exact physical order side-by-side along J3 7-pin header):
 * 
 *  J3 Pin # | Module Pin Label | Function            | ESP32 GPIO Pin (Consecutive Side-by-Side)
 * ----------+------------------+---------------------+------------------------------------------
 *  Pin 1    | INT              | MCP2515 Interrupt   | GPIO 10
 *  Pin 2    | SCK              | SPI Clock           | GPIO 11
 *  Pin 3    | SI (MOSI)        | SPI Master In       | GPIO 12
 *  Pin 4    | SO (MISO)        | SPI Master Out      | GPIO 13
 *  Pin 5    | CS               | SPI Chip Select     | GPIO 14
 *  Pin 6    | VCC              | 5V Power Supply     | 5V / VIN
 *  Pin 7    | GND              | Ground Reference    | GND
 * 
 *  CAN Header (J2):
 *  Pin 1 -> CAN-H (Fault-Tolerant CAN High)
 *  Pin 2 -> CAN-L (Fault-Tolerant CAN Low)
 * 
 *  Transceiver Power & Vehicle Ground Header (J1) (Mandatory for TJA1055 operation):
 *  Pin 1 -> GND (Car Ground / Vehicle Chassis GND)
 *  Pin 2 -> BAT (12V Battery / Vehicle VBAT Rail - Powers TJA1055 BAT pin)
 */

// Pin Mapping for ESP32 (adjacent GPIOs matching physical J3 pin order 1..5)
static const int mcp_int_pin  = 10;
static const int mcp_sck_pin  = 11;
static const int mcp_mosi_pin = 12;
static const int mcp_miso_pin = 13;
static const int mcp_cs_pin   = 14;

void setup()
{
    Serial.begin(57600);

    Serial.println("Starting lhe-ftcan ESP32 Bridge...");

    // Initialize fault-tolerant CAN driver with custom SPI pins and FreeRTOS task
    if (lhe_ftcan::begin(mcp_cs_pin, mcp_int_pin, mcp_sck_pin, mcp_miso_pin, mcp_mosi_pin,
                         lhe_ftcan::can_speed::speed_83k3, lhe_ftcan::can_clock::clock_8mhz))
    {
        Serial.println("MCP2515 Initialized Successfully on Core 0!");
    }
    else
    {
        Serial.println("MCP2515 Initialization Failed!");
        while (1) { delay(1000); }
    }
}

void loop()
{
    uint8_t rx_msg_buf[sizeof(can_message) + 8];
    can_message& current_msg = *(can_message*)rx_msg_buf;

    // Block for up to 100 ms waiting for the CAN task to dequeue a decoded frame
    if (lhe_ftcan::receive_message(current_msg, 100))
    {
        Serial.printf("ID 0x%04X (%s) DLC %d :", 
                      current_msg.get_id(), 
                      current_msg.id.bits.is_extended ? "EXT" : "STD", 
                      current_msg.get_data_length());

        const uint8_t* msg_data = current_msg.get_data();
        for (int i = 0; i < current_msg.get_data_length(); i++)
        {
            Serial.printf(" %02X", msg_data[i]);
        }
        Serial.println();
    }

    // Periodic bus health check & auto-recovery
    static uint32_t last_reg_check = 0;
    if (millis() - last_reg_check >= 2000)
    {
        last_reg_check = millis();
        uint8_t canintf, eflg;
        lhe_ftcan::bus_recovery_status status = lhe_ftcan::check_bus_error_and_recover(canintf, eflg);
        if (status == lhe_ftcan::bus_recovery_status::recovery_successful)
        {
            Serial.println("CAN bus error detected: Auto-recovery successful!");
        }
        else if (status == lhe_ftcan::bus_recovery_status::recovery_failed)
        {
            Serial.println("CAN bus error detected: Auto-recovery FAILED!");
        }
    }
}
