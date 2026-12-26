#pragma once

/**
 * @file lhe_ftcan.hpp
 * @brief Fault-Tolerant Low-Speed CAN (ISO 11898-3) driver library for MCP2515 and TJA1055.
 * 
 * Specifically designed for the Lenhard Electronics (LHE) Fault-Tolerant CAN Module "LHE_FTCAN"
 * (Microchip MCP2515 stand-alone CAN controller + NXP TJA1055T fault-tolerant CAN transceiver
 * with 8.000 MHz crystal oscillator).
 * 
 * Note: Requires 5V VCC for logic / MCP2515 and a mandatory 12V vehicle VBAT supply connected to the
 * TJA1055 BAT pin (J1 BAT), as well as a common vehicle ground connection (J1 GND), for the fault-tolerant
 * CAN physical layer to function.
 * 
 * Supports Arduino (AVR, SAMD, RP2040) and ESP32 (FreeRTOS Core 0 background task & queue).
 */

#include <Arduino.h>

/**
 * @brief Structure representing a CAN message frame.
 */
#pragma pack(push, 1)
struct can_message
{
    union
    {
        uint32_t raw;                 ///< Raw 32-bit value containing ID and flags
        struct
        {
            uint32_t std : 11;         ///< 11-bit standard ID
        } std_bits;
        struct
        {
            uint32_t ext : 29;         ///< 29-bit extended ID
        } ext_bits;
        struct
        {
            uint32_t r1 : 1;          ///< Physical CAN reserved bit (LSB, bit 0, transmitted last)
            uint32_t ext_id : 18;     ///< Extended 18-bit ID portion (bits 1-18)
            uint32_t is_extended : 1; ///< IDE flag (bit 19, 0 = Standard, 1 = Extended)
            uint32_t rtr : 1;         ///< RTR flag (bit 20)
            uint32_t std_id : 11;     ///< Standard 11-bit ID portion (MSB, bits 21-31, transmitted first)
        } bits;
    } id;
    uint8_t dlc;                      ///< Data Length Code (0-8 bytes)

    /**
     * @brief Gets the total length of the message in bytes.
     * 
     * @return The total length of the message (structure + data).
     */
    inline uint8_t          get_length()      const { return sizeof(can_message) + dlc; }

    /**
     * @brief Gets the length of the data portion of the message.
     * 
     * @return The length of the data (0-8 bytes).
     */
    inline uint8_t          get_data_length() const { return dlc; }

    /**
     * @brief Gets the pointer to the data portion of the message.
     * 
     * @return A pointer to the data.
     */
    inline const uint8_t*   get_data()        const { return reinterpret_cast<const uint8_t*>(this) + sizeof(can_message); }

    /**
     * @brief Gets the full CAN ID.
     * 
     * @return The 11-bit standard ID or the reconstructed 29-bit extended ID.
     */
    inline uint32_t get_id() const
    {
        if (id.bits.is_extended)
        {
            return (((uint32_t)id.bits.std_id) << 18) | id.bits.ext_id;
        }
        return id.bits.std_id;
    }
};
#pragma pack(pop)

/**
 * @brief Driver namespace for managing MCP2515 over SPI in a fault-tolerant manner.
 */
namespace lhe_ftcan
{
    /**
     * @brief Supported low-speed fault-tolerant CAN bit rates.
     */
    enum class can_speed
    {
        speed_50k,   ///< 50 kbps
        speed_83k3,  ///< 83.333 kbps (default)
        speed_100k,  ///< 100 kbps
        speed_125k   ///< 125 kbps
    };

    /**
     * @brief Supported MCP2515 crystal clock frequencies.
     */
    enum class can_clock
    {
        clock_8mhz,  ///< 8 MHz Crystal
        clock_12mhz, ///< 12 MHz Crystal
        clock_16mhz  ///< 16 MHz Crystal
    };

    /**
     * @brief Supported MCP2515 CAN controller operating modes.
     */
    enum class can_mode
    {
        normal,      ///< Normal operation: receives frames, sends ACK bits, and allows transmitting.
        listen_only  ///< Listen-only (silent) mode: receives frames without sending ACK bits, error frames, or transmitting.
    };

    /**
     * @brief Result status of the bus error check and recovery process.
     */
    enum bus_recovery_status
    {
        no_error,
        recovery_successful,
        recovery_failed,
        spi_mutex_timeout_dump,
        spi_mutex_timeout_recovery
    };

#if defined(ARDUINO_ARCH_ESP32) || defined(ESP32)
    /**
     * @brief ESP32: Initializes SPI with custom GPIO pin mapping, sets up FreeRTOS
     *        task pinned to Core 0 and queue, configures MCP2515 registers and attaches ISR.
     * 
     * @param mcp_cs_pin Chip Select pin connected to MCP2515.
     * @param mcp_int_pin Interrupt pin connected to MCP2515 INT output.
     * @param sck_pin SPI Clock pin.
     * @param miso_pin SPI MISO pin.
     * @param mosi_pin SPI MOSI pin.
     * @param speed CAN bus speed setting.
     * @param clock Crystal oscillator clock frequency.
     * @param mode CAN controller operating mode (normal or listen_only).
     * @return true if initialization and mode verification succeeded, false otherwise.
     */
    bool begin(int mcp_cs_pin, int mcp_int_pin, int sck_pin, int miso_pin, int mosi_pin, can_speed speed = can_speed::speed_83k3, can_clock clock = can_clock::clock_8mhz, can_mode mode = can_mode::normal);
#endif

    /**
     * @brief Standard Arduino & Default SPI: Initializes SPI using hardware SPI pins,
     *        configures MCP2515 registers, and sets up reception.
     * 
     * @param mcp_cs_pin Chip Select pin connected to MCP2515.
     * @param mcp_int_pin Interrupt pin connected to MCP2515 INT output (-1 for polling mode).
     * @param speed CAN bus speed setting.
     * @param clock Crystal oscillator clock frequency.
     * @param mode CAN controller operating mode (normal or listen_only).
     * @return true if initialization and mode verification succeeded, false otherwise.
     */
    bool begin(int mcp_cs_pin, int mcp_int_pin = -1, can_speed speed = can_speed::speed_83k3, can_clock clock = can_clock::clock_8mhz, can_mode mode = can_mode::normal);

    /**
     * @brief Switches the MCP2515 operating mode at runtime.
     * 
     * @param mode Target operating mode (normal or listen_only).
     * @return true if mode transition verification succeeded, false if uninitialized, SPI mutex timed out, or transition failed.
     */
    bool set_mode(can_mode mode);

    /**
     * @brief Gets the currently active MCP2515 operating mode.
     * 
     * @return The active can_mode.
     */
    can_mode get_mode();

    /**
     * @brief Sets standard 11-bit ID filter and mask for RXB0.
     * 
     * @param filter_id The standard CAN ID to match.
     * @param mask The mask to apply (e.g., 0x7FF for exact match, 0x000 to disable filtering).
     * @return true if configuration succeeded.
     */
    bool configure_standard_filter(uint16_t filter_id, uint16_t mask);

    /**
     * @brief Disables the hardware standard filter and configures RXB0 to accept all frames.
     * 
     * @return true if configuration succeeded.
     */
    bool disable_filter();

    /**
     * @brief Sends a CAN message using the primary transmit buffer (TXB0).
     * 
     * @param msg Reference to the can_message structure to transmit.
     * @return true if the message was queued successfully for transmission, false if the controller is in listen_only mode, the transmit buffer was busy, or SPI mutex could not be acquired.
     */
    bool send_message(const can_message& msg);

    /**
     * @brief Reads a received CAN message from the queue / buffer.
     * 
     * @param msg Reference to the can_message structure to populate.
     * @param timeout_ms Maximum time to wait in milliseconds (0 = non-blocking check).
     * @return true if a message was successfully retrieved, false otherwise.
     */
    bool receive_message(can_message& msg, uint32_t timeout_ms = 0);

    /**
     * @brief Checks the MCP2515 error flags (EFLG) and interrupt flags (CANINTF).
     *        Triggers a full reset and re-initialization of the controller if
     *        bus error states are detected.
     * @return The status of the bus error check and recovery operation.
     */
    bus_recovery_status check_bus_error_and_recover(uint8_t& out_canintf, uint8_t& out_eflg);
}
