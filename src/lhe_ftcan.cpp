#include "lhe_ftcan.hpp"
#include <SPI.h>

namespace lhe_ftcan
{
    // --- Private variables & configuration ---
    static int g_mcp_cs_pin = -1;
    static int g_mcp_int_pin = -1;
    static SPISettings spi_settings(2000000, MSBFIRST, SPI_MODE0);

    static can_speed g_can_speed = can_speed::speed_83k3;
    static can_clock g_can_clock = can_clock::clock_8mhz;
    static can_mode g_can_mode = can_mode::normal;
    static bool g_filter_enabled = false;
    static uint16_t g_filter_id = 0;
    static uint16_t g_filter_mask = 0;

    // --- MCP2515 SPI Command Bytes & Registers ---
    static const uint8_t CMD_READ_RX_BUF0 = 0x90;
    static const uint8_t CMD_BIT_MODIFY   = 0x05;
    static const uint8_t CMD_LOAD_TX0     = 0x40;
    static const uint8_t CMD_RTS_TX0      = 0x81;
    static const uint8_t CMD_RESET        = 0xC0;
    static const uint8_t CMD_WRITE        = 0x02;
    static const uint8_t CMD_READ         = 0x03;

    static const uint8_t REG_CANINTF      = 0x2C;
    static const uint8_t REG_TXB0CTRL     = 0x30;
    static const uint8_t REG_CNF3         = 0x28;
    static const uint8_t REG_CNF2         = 0x29;
    static const uint8_t REG_CNF1         = 0x2A;
    static const uint8_t REG_CANINTE      = 0x2B;
    static const uint8_t REG_CANSTAT      = 0x0E;
    static const uint8_t REG_CANCTRL      = 0x0F;
    static const uint8_t REG_RXB0CTRL     = 0x60;

    static const uint8_t MODE_MASK        = 0xE0;
    static const uint8_t MODE_NORMAL      = 0x00;
    static const uint8_t MODE_LISTEN_ONLY = 0x60;

#if defined(ARDUINO_ARCH_ESP32) || defined(ESP32)
    // --- ESP32 FreeRTOS Handles ---
    static TaskHandle_t can_task_handle = NULL;
    static QueueHandle_t can_rx_queue = NULL;
    static SemaphoreHandle_t g_spi_mutex = NULL;

    static inline bool lock_spi(uint32_t timeout_ms)
    {
        if (g_spi_mutex == NULL) return true;
        return xSemaphoreTake(g_spi_mutex, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
    }

    static inline void unlock_spi()
    {
        if (g_spi_mutex != NULL)
        {
            xSemaphoreGive(g_spi_mutex);
        }
    }
#else
    static inline bool lock_spi(uint32_t /*timeout_ms*/)
    {
        return true;
    }

    static inline void unlock_spi()
    {
    }
#endif

    /**
     * @brief Maps a can_mode value to the MCP2515 CANCTRL REQOP[2:0] / CANSTAT OPMOD[2:0] bits.
     */
    static uint8_t mode_to_canctrl_bits(can_mode mode)
    {
        switch (mode)
        {
            case can_mode::listen_only:
                return MODE_LISTEN_ONLY;
            case can_mode::normal:
            default:
                return MODE_NORMAL;
        }
    }

    /**
     * @brief Requests an MCP2515 operating mode change and waits for CANSTAT confirmation.
     * 
     * @return true if CANSTAT reported the requested mode within the timeout window, false otherwise.
     */
    static bool switch_mcp2515_mode(can_mode mode)
    {
        const uint8_t target_mode = mode_to_canctrl_bits(mode);

        SPI.beginTransaction(spi_settings);

        // Clear any pending TXREQ in TXB0CTRL before entering Listen-Only Mode
        if (mode == can_mode::listen_only)
        {
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_BIT_MODIFY);
            SPI.transfer(REG_TXB0CTRL);
            SPI.transfer(0x08);
            SPI.transfer(0x00);
            digitalWrite(g_mcp_cs_pin, HIGH);
        }

        // Write REQOP[2:0] bits in CANCTRL
        digitalWrite(g_mcp_cs_pin, LOW);
        SPI.transfer(CMD_BIT_MODIFY);
        SPI.transfer(REG_CANCTRL);
        SPI.transfer(MODE_MASK);
        SPI.transfer(target_mode);
        digitalWrite(g_mcp_cs_pin, HIGH);

        SPI.endTransaction();

        // Poll CANSTAT (OPMOD[2:0]) until the hardware confirms the transition (up to 20 ms)
        uint32_t start = millis();
        while (true)
        {
            SPI.beginTransaction(spi_settings);
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_READ);
            SPI.transfer(REG_CANSTAT);
            uint8_t canstat = SPI.transfer(0x00);
            digitalWrite(g_mcp_cs_pin, HIGH);
            SPI.endTransaction();

            if ((canstat & MODE_MASK) == target_mode)
            {
                return true;
            }

            if (millis() - start >= 20)
            {
                return false;
            }

            yield();
        }
    }

    /**
     * @brief Resets and programs bit timing and register configurations on the MCP2515,
     *        then enters the configured operating mode (g_can_mode).
     * 
     * @return true if the configured operating mode transition was successfully confirmed, false otherwise.
     */
    static bool init_mcp2515()
    {
        SPI.beginTransaction(spi_settings);

        // Step 1: Hard reset -- puts MCP2515 into Configuration Mode automatically.
        digitalWrite(g_mcp_cs_pin, LOW);
        SPI.transfer(CMD_RESET);
        digitalWrite(g_mcp_cs_pin, HIGH);
        delay(10);

        // Step 2: Bit timing based on configured crystal clock and speed
        uint8_t cnf3_val = 0x07;
        uint8_t cnf2_val = 0xBE;
        uint8_t cnf1_val = 0x01;

        switch (g_can_clock)
        {
            case can_clock::clock_8mhz:
            {
                switch (g_can_speed)
                {
                    case can_speed::speed_50k:
                    {
                        cnf3_val = 0x05;
                        cnf2_val = 0xB8;
                        cnf1_val = 0x07;
                        break;
                    }
                    case can_speed::speed_83k3:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBE;
                        cnf1_val = 0x01;
                        break;
                    }
                    case can_speed::speed_100k:
                    {
                        cnf3_val = 0x05;
                        cnf2_val = 0xB8;
                        cnf1_val = 0x03;
                        break;
                    }
                    case can_speed::speed_125k:
                    {
                        cnf3_val = 0x05;
                        cnf2_val = 0xB8;
                        cnf1_val = 0x01;
                        break;
                    }
                }
                break;
            }
            case can_clock::clock_12mhz:
            {
                switch (g_can_speed)
                {
                    case can_speed::speed_50k:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBF;
                        cnf1_val = 0x0B;
                        break;
                    }
                    case can_speed::speed_83k3:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xF1;
                        cnf1_val = 0x03;
                        break;
                    }
                    case can_speed::speed_100k:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBF;
                        cnf1_val = 0x05;
                        break;
                    }
                    case can_speed::speed_125k:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBF;
                        cnf1_val = 0x04;
                        break;
                    }
                }
                break;
            }
            case can_clock::clock_16mhz:
            {
                switch (g_can_speed)
                {
                    case can_speed::speed_50k:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBE;
                        cnf1_val = 0x07;
                        break;
                    }
                    case can_speed::speed_83k3:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBF;
                        cnf1_val = 0x03;
                        break;
                    }
                    case can_speed::speed_100k:
                    {
                        cnf3_val = 0x07;
                        cnf2_val = 0xBE;
                        cnf1_val = 0x03;
                        break;
                    }
                    case can_speed::speed_125k:
                    {
                        cnf3_val = 0x05;
                        cnf2_val = 0xB8;
                        cnf1_val = 0x03;
                        break;
                    }
                }
                break;
            }
        }

        digitalWrite(g_mcp_cs_pin, LOW);
        SPI.transfer(CMD_WRITE);
        SPI.transfer(REG_CNF3);
        SPI.transfer(cnf3_val);
        SPI.transfer(cnf2_val);
        SPI.transfer(cnf1_val);
        digitalWrite(g_mcp_cs_pin, HIGH);

        // Step 3: Configure filters/masks if enabled, otherwise accept all.
        if (g_filter_enabled)
        {
            // Write Mask 0
            uint8_t mask_sidh = (g_filter_mask >> 3) & 0xFF;
            uint8_t mask_sidl = (g_filter_mask & 0x07) << 5;
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_WRITE);
            SPI.transfer(0x20); // RXM0SIDH
            SPI.transfer(mask_sidh);
            SPI.transfer(mask_sidl);
            SPI.transfer(0x00); // RXM0EID8
            SPI.transfer(0x00); // RXM0EID0
            digitalWrite(g_mcp_cs_pin, HIGH);

            // Write Filter 0
            uint8_t filter_sidh = (g_filter_id >> 3) & 0xFF;
            uint8_t filter_sidl = (g_filter_id & 0x07) << 5;
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_WRITE);
            SPI.transfer(0x00); // RXF0SIDH
            SPI.transfer(filter_sidh);
            SPI.transfer(filter_sidl);
            SPI.transfer(0x00); // RXF0EID8
            SPI.transfer(0x00); // RXF0EID0
            digitalWrite(g_mcp_cs_pin, HIGH);

            // Configure RX Buffer 0 to accept standard and extended messages using filters.
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_WRITE);
            SPI.transfer(REG_RXB0CTRL);
            SPI.transfer(0x00); // Use filters
            digitalWrite(g_mcp_cs_pin, HIGH);
        }
        else
        {
            // Configure RX Buffer 0 to accept all frames regardless of ID.
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_WRITE);
            SPI.transfer(REG_RXB0CTRL);
            SPI.transfer(0x60); // Accept all
            digitalWrite(g_mcp_cs_pin, HIGH);
        }

        // Step 4: Enable only RX Buffer 0 Full interrupt (RX0IE).
        digitalWrite(g_mcp_cs_pin, LOW);
        SPI.transfer(CMD_WRITE);
        SPI.transfer(REG_CANINTE);
        SPI.transfer(0x01);
        digitalWrite(g_mcp_cs_pin, HIGH);

        SPI.endTransaction();

        // Step 5: Leave Configuration Mode to the configured operating mode and verify via CANSTAT.
        return switch_mcp2515_mode(g_can_mode);
    }

    /**
     * @brief Helper function to read a CAN message directly from RXB0 over SPI.
     */
    static bool read_rxb0(can_message& msg)
    {
        SPI.beginTransaction(spi_settings);

        digitalWrite(g_mcp_cs_pin, LOW);
        SPI.transfer(CMD_READ_RX_BUF0);
        uint8_t sidh = SPI.transfer(0x00);
        uint8_t sidl = SPI.transfer(0x00);
        uint8_t eid8 = SPI.transfer(0x00);
        uint8_t eid0 = SPI.transfer(0x00);
        uint8_t dlc  = SPI.transfer(0x00);

        msg.dlc = dlc & 0x0F;
        if (msg.get_data_length() > 8)
        {
            msg.dlc = 8;
        }

        uint8_t* msg_data = (uint8_t*)msg.get_data();
        for (int i = 0; i < 8; i++)
        {
            uint8_t b = SPI.transfer(0x00);
            if (i < msg.dlc)
            {
                msg_data[i] = b;
            }
        }
        digitalWrite(g_mcp_cs_pin, HIGH);

        msg.id.raw = 0;

        // Decode CAN ID from registers
        if (sidl & 0x08)
        {
            // Extended ID (29-bit)
            msg.id.bits.is_extended = 1;
            msg.id.bits.std_id = ((uint32_t)sidh << 3) | (sidl >> 5);
            msg.id.bits.ext_id = (((uint32_t)(sidl & 0x03) << 16) | ((uint32_t)eid8 << 8) | eid0);
        }
        else
        {
            // Standard ID (11-bit)
            msg.id.bits.is_extended = 0;
            msg.id.bits.std_id = ((uint32_t)sidh << 3) | (sidl >> 5);
            msg.id.bits.ext_id = 0;
        }

        // Clear RX0IF in CANINTF to re-arm INT line
        digitalWrite(g_mcp_cs_pin, LOW);
        SPI.transfer(CMD_BIT_MODIFY);
        SPI.transfer(REG_CANINTF);
        SPI.transfer(0x01);
        SPI.transfer(0x00);
        digitalWrite(g_mcp_cs_pin, HIGH);

        SPI.endTransaction();
        return true;
    }

#if defined(ARDUINO_ARCH_ESP32) || defined(ESP32)
    /**
     * @brief ISR for the MCP2515 INT pin on ESP32.
     */
    static void IRAM_ATTR mcp2515_esp32_isr()
    {
        BaseType_t x_higher_priority_task_woken = pdFALSE;
        vTaskNotifyGiveFromISR(can_task_handle, &x_higher_priority_task_woken);
        if (x_higher_priority_task_woken)
        {
            portYIELD_FROM_ISR();
        }
    }

    /**
     * @brief FreeRTOS task pinned to Core 0 for ESP32.
     */
    static void can_processing_task(void *pv_parameters)
    {
        uint8_t msg_buf[sizeof(can_message) + 8];
        can_message& msg = *(can_message*)msg_buf;

        while (1)
        {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

            if (lock_spi(10))
            {
                read_rxb0(msg);
                unlock_spi();
            }

            xQueueSendToBack(can_rx_queue, msg_buf, 0);
        }
    }

    bool begin(int mcp_cs_pin, int mcp_int_pin, int sck_pin, int miso_pin, int mosi_pin, can_speed speed, can_clock clock, can_mode mode)
    {
        g_mcp_cs_pin = mcp_cs_pin;
        g_mcp_int_pin = mcp_int_pin;
        g_can_speed = speed;
        g_can_clock = clock;
        g_can_mode = mode;

        pinMode(g_mcp_cs_pin, OUTPUT);
        digitalWrite(g_mcp_cs_pin, HIGH);

        if (g_mcp_int_pin != -1)
        {
            pinMode(g_mcp_int_pin, INPUT_PULLUP);
        }

        if (can_rx_queue == NULL)
        {
            can_rx_queue = xQueueCreate(64, sizeof(can_message) + 8);
        }
        if (g_spi_mutex == NULL)
        {
            g_spi_mutex = xSemaphoreCreateMutex();
        }

        SPI.begin(sck_pin, miso_pin, mosi_pin, g_mcp_cs_pin);

        if (!init_mcp2515())
        {
            return false;
        }

        if (can_task_handle == NULL)
        {
            xTaskCreatePinnedToCore
            (
                can_processing_task,
                "CAN_Processor",
                4096,
                NULL,
                configMAX_PRIORITIES - 1,
                &can_task_handle,
                0
            );
        }

        if (g_mcp_int_pin != -1)
        {
            attachInterrupt(digitalPinToInterrupt(g_mcp_int_pin), mcp2515_esp32_isr, FALLING);
        }

        return true;
    }
#endif

    bool begin(int mcp_cs_pin, int mcp_int_pin, can_speed speed, can_clock clock, can_mode mode)
    {
#if defined(ARDUINO_ARCH_ESP32) || defined(ESP32)
        // Use default hardware SPI on ESP32
        return begin(mcp_cs_pin, mcp_int_pin, SCK, MISO, MOSI, speed, clock, mode);
#else
        g_mcp_cs_pin = mcp_cs_pin;
        g_mcp_int_pin = mcp_int_pin;
        g_can_speed = speed;
        g_can_clock = clock;
        g_can_mode = mode;

        pinMode(g_mcp_cs_pin, OUTPUT);
        digitalWrite(g_mcp_cs_pin, HIGH);

        if (g_mcp_int_pin != -1)
        {
            pinMode(g_mcp_int_pin, INPUT_PULLUP);
        }

        SPI.begin();

        return init_mcp2515();
#endif
    }

    bool set_mode(can_mode mode)
    {
        if (g_mcp_cs_pin == -1)
        {
            return false;
        }

        if (lock_spi(100))
        {
            bool success = switch_mcp2515_mode(mode);
            if (success)
            {
                g_can_mode = mode;
            }
            unlock_spi();
            return success;
        }
        return false;
    }

    can_mode get_mode()
    {
        return g_can_mode;
    }

    bool configure_standard_filter(uint16_t filter_id, uint16_t mask)
    {
        g_filter_enabled = true;
        g_filter_id = filter_id;
        g_filter_mask = mask;

        if (g_mcp_cs_pin != -1)
        {
            if (lock_spi(100))
            {
                bool success = init_mcp2515();
                unlock_spi();
                return success;
            }
            return false;
        }
        return true;
    }

    bool disable_filter()
    {
        g_filter_enabled = false;
        g_filter_id = 0;
        g_filter_mask = 0;

        if (g_mcp_cs_pin != -1)
        {
            if (lock_spi(100))
            {
                bool success = init_mcp2515();
                unlock_spi();
                return success;
            }
            return false;
        }
        return true;
    }

    bool send_message(const can_message& msg)
    {
        if (lock_spi(50))
        {
            if (g_can_mode == can_mode::listen_only)
            {
                unlock_spi();
                return false;
            }

            SPI.beginTransaction(spi_settings);

            // Read TXB0CTRL to check if TXREQ is set (busy)
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_READ);
            SPI.transfer(REG_TXB0CTRL);
            uint8_t txb0ctrl = SPI.transfer(0x00);
            digitalWrite(g_mcp_cs_pin, HIGH);

            // Bit 3 is TXREQ. If set, transmit buffer is busy.
            if (txb0ctrl & 0x08)
            {
                SPI.endTransaction();
                unlock_spi();
                return false;
            }

            // Format ID registers
            uint8_t sidh, sidl, eid8, eid0;
            if (msg.id.bits.is_extended)
            {
                // Extended 29-bit ID
                sidh = (msg.id.bits.std_id >> 3) & 0xFF;
                sidl = ((msg.id.bits.std_id & 0x07) << 5) | 0x08 | ((msg.id.bits.ext_id >> 16) & 0x03);
                eid8 = (msg.id.bits.ext_id >> 8) & 0xFF;
                eid0 = msg.id.bits.ext_id & 0xFF;
            }
            else
            {
                // Standard 11-bit ID
                sidh = (msg.id.bits.std_id >> 3) & 0xFF;
                sidl = (msg.id.bits.std_id & 0x07) << 5;
                eid8 = 0;
                eid0 = 0;
            }

            // Load TXB0 buffer
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_LOAD_TX0);
            SPI.transfer(sidh);
            SPI.transfer(sidl);
            SPI.transfer(eid8);
            SPI.transfer(eid0);
            SPI.transfer(msg.get_data_length() & 0x0F);

            const uint8_t* msg_data = msg.get_data();
            for (int i = 0; i < (msg.get_data_length() & 0x0F); i++)
            {
                SPI.transfer(msg_data[i]);
            }
            digitalWrite(g_mcp_cs_pin, HIGH);

            // Request to Send TXB0
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_RTS_TX0);
            digitalWrite(g_mcp_cs_pin, HIGH);

            SPI.endTransaction();
            unlock_spi();
            return true;
        }
        return false;
    }

    bool receive_message(can_message& msg, uint32_t timeout_ms)
    {
#if defined(ARDUINO_ARCH_ESP32) || defined(ESP32)
        if (can_rx_queue == NULL)
        {
            return false;
        }
        return xQueueReceive(can_rx_queue, &msg, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
#else
        uint32_t start = millis();
        do
        {
            // Check if INT pin is LOW (message ready in MCP2515)
            bool msg_ready = false;
            if (g_mcp_int_pin != -1)
            {
                msg_ready = (digitalRead(g_mcp_int_pin) == LOW);
            }
            else
            {
                // Poll CANINTF register directly
                SPI.beginTransaction(spi_settings);
                digitalWrite(g_mcp_cs_pin, LOW);
                SPI.transfer(CMD_READ);
                SPI.transfer(REG_CANINTF);
                uint8_t flags = SPI.transfer(0x00);
                digitalWrite(g_mcp_cs_pin, HIGH);
                SPI.endTransaction();
                msg_ready = (flags & 0x01);
            }

            if (msg_ready)
            {
                return read_rxb0(msg);
            }

            if (timeout_ms > 0)
            {
                yield();
            }
        } while (timeout_ms > 0 && (millis() - start <= timeout_ms));

        return false;
#endif
    }

    bus_recovery_status check_bus_error_and_recover(uint8_t& out_canintf, uint8_t& out_eflg)
    {
        out_canintf = 0;
        out_eflg = 0;

        if (lock_spi(20))
        {
            SPI.beginTransaction(spi_settings);
            digitalWrite(g_mcp_cs_pin, LOW);
            SPI.transfer(CMD_READ);
            SPI.transfer(REG_CANINTF); // Start at CANINTF (0x2C)

            uint8_t canintf = SPI.transfer(0x00); // 0x2C: CANINTF
            SPI.transfer(0x00);                   // 0x2D: CANINTE -- discard
            uint8_t eflg    = SPI.transfer(0x00); // 0x2E: EFLG
            digitalWrite(g_mcp_cs_pin, HIGH);
            SPI.endTransaction();
            unlock_spi();

            out_canintf = canintf;
            out_eflg = eflg;

            // EFLG error bits (mask 0x78) or CANINTF error bits (mask 0xA0)
            if ((eflg & 0x78) || (canintf & 0xA0))
            {
                if (lock_spi(50))
                {
                    bool ok = init_mcp2515();
                    unlock_spi();

                    if (ok)
                    {
                        return bus_recovery_status::recovery_successful;
                    }
                    else
                    {
                        return bus_recovery_status::recovery_failed;
                    }
                }
                else
                {
                    return bus_recovery_status::spi_mutex_timeout_recovery;
                }
            }

            return bus_recovery_status::no_error;
        }
        else
        {
            return bus_recovery_status::spi_mutex_timeout_dump;
        }
    }
}
