/**
 * @file max6675.hpp
 * @brief MAX6675 K-Thermocouple-to-Digital Converter Driver
 *
 * This driver supports multiple MAX6675 devices on a shared SPI2 bus.
 * Each instance uses a separate chip select (CS) pin.
 *
 * SPI2 Pin Configuration:
 *   - SCK:  PB10 (AF5)
 *   - MISO: PC2  (AF5)
 *   - MOSI: PC3  (AF5)
 */

#ifndef MAX6675_HPP
#define MAX6675_HPP

#include "stm32f4xx_hal.h"

class MAX6675 {
public:
    /**
     * @brief Construct a MAX6675 instance with specified CS pin
     * @param cs_port GPIO port for chip select (e.g., GPIOA)
     * @param cs_pin GPIO pin for chip select (e.g., GPIO_PIN_4)
     */
    MAX6675(GPIO_TypeDef* cs_port, uint16_t cs_pin);

    /**
     * @brief Initialize the MAX6675 device
     *
     * Initializes SPI2 (shared across all instances) and configures the CS pin.
     * Safe to call multiple times - SPI2 is only initialized once.
     *
     * @return HAL_OK on success, HAL_ERROR on failure
     */
    HAL_StatusTypeDef init();

    /**
     * @brief Read temperature from the thermocouple
     * @param temperature_c Output: temperature in degrees Celsius
     * @return HAL_OK on success, HAL_ERROR if thermocouple is disconnected or SPI fails
     */
    HAL_StatusTypeDef readTemperature(float& temperature_c);

    /**
     * @brief Read raw 16-bit data from MAX6675
     * @param raw_data Output: raw 16-bit value from device
     * @return HAL_OK on success, HAL_ERROR on failure
     */
    HAL_StatusTypeDef readRaw(uint16_t& raw_data);

    /**
     * @brief Check if thermocouple is connected
     * @return true if connected, false if open circuit detected
     */
    bool isThermocoupleConnected();

    /**
     * @brief Get the last raw reading (cached from last read operation)
     * @return Last raw 16-bit value read from device
     */
    uint16_t getLastRawReading() const { return last_raw_reading_; }

private:
    GPIO_TypeDef* cs_port_;
    uint16_t cs_pin_;
    uint16_t last_raw_reading_;
    bool initialized_;

    void csSelect();
    void csDeselect();

    static bool spi_initialized_;
    static SPI_HandleTypeDef hspi2_;

    static HAL_StatusTypeDef initSPI2();
};

#endif // MAX6675_HPP
