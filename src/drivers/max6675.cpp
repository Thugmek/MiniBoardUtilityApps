/**
 * @file max6675.cpp
 * @brief MAX6675 K-Thermocouple-to-Digital Converter Driver Implementation
 */

#include "max6675.hpp"

// Static member initialization
bool MAX6675::spi_initialized_ = false;
SPI_HandleTypeDef MAX6675::hspi2_ = {};

// MAX6675 data format:
// Bit 15:    Dummy sign bit (always 0)
// Bits 14-3: 12-bit temperature (0.25°C per LSB)
// Bit 2:     Thermocouple input (1 = open, 0 = connected)
// Bit 1:     Device ID (always 0)
// Bit 0:     Tri-state
static constexpr uint16_t THERMOCOUPLE_OPEN_BIT = 0x0004;
static constexpr float TEMPERATURE_RESOLUTION = 0.25f;

MAX6675::MAX6675(GPIO_TypeDef* cs_port, uint16_t cs_pin)
    : cs_port_(cs_port)
    , cs_pin_(cs_pin)
    , last_raw_reading_(0)
    , initialized_(false)
{
}

HAL_StatusTypeDef MAX6675::init()
{
    if (initialized_) {
        return HAL_OK;
    }

    // Initialize shared SPI2 bus (only once)
    if (!spi_initialized_) {
        HAL_StatusTypeDef status = initSPI2();
        if (status != HAL_OK) {
            return status;
        }
    }

    // Enable GPIO clock for CS pin port
    if (cs_port_ == GPIOA) {
        __HAL_RCC_GPIOA_CLK_ENABLE();
    } else if (cs_port_ == GPIOB) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
    } else if (cs_port_ == GPIOC) {
        __HAL_RCC_GPIOC_CLK_ENABLE();
    } else if (cs_port_ == GPIOD) {
        __HAL_RCC_GPIOD_CLK_ENABLE();
    } else if (cs_port_ == GPIOE) {
        __HAL_RCC_GPIOE_CLK_ENABLE();
    } else if (cs_port_ == GPIOF) {
        __HAL_RCC_GPIOF_CLK_ENABLE();
    } else if (cs_port_ == GPIOG) {
        __HAL_RCC_GPIOG_CLK_ENABLE();
    } else if (cs_port_ == GPIOH) {
        __HAL_RCC_GPIOH_CLK_ENABLE();
    } else if (cs_port_ == GPIOI) {
        __HAL_RCC_GPIOI_CLK_ENABLE();
    }

    // Configure CS pin as output, initially high (deselected)
    GPIO_InitTypeDef gpio_init = {};
    gpio_init.Pin = cs_pin_;
    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(cs_port_, &gpio_init);

    // Ensure CS is high (device deselected)
    csDeselect();

    initialized_ = true;
    return HAL_OK;
}

HAL_StatusTypeDef MAX6675::initSPI2()
{
    // Enable clocks for SPI2 and GPIO ports
    __HAL_RCC_SPI2_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();  // PB10 (SCK)
    __HAL_RCC_GPIOC_CLK_ENABLE();  // PC2 (MISO), PC3 (MOSI)

    // Configure SPI2 pins
    // PB10 - SPI2_SCK (AF5)
    GPIO_InitTypeDef gpio_init = {};
    gpio_init.Pin = GPIO_PIN_10;
    gpio_init.Mode = GPIO_MODE_AF_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init.Alternate = GPIO_AF5_SPI2;
    HAL_GPIO_Init(GPIOB, &gpio_init);

    // PC2 - SPI2_MISO (AF5)
    gpio_init.Pin = GPIO_PIN_2;
    gpio_init.Mode = GPIO_MODE_AF_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init.Alternate = GPIO_AF5_SPI2;
    HAL_GPIO_Init(GPIOC, &gpio_init);

    // PC3 - SPI2_MOSI (AF5) - not used by MAX6675 but configured for completeness
    gpio_init.Pin = GPIO_PIN_3;
    gpio_init.Mode = GPIO_MODE_AF_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init.Alternate = GPIO_AF5_SPI2;
    HAL_GPIO_Init(GPIOC, &gpio_init);

    // Configure SPI2
    // MAX6675 specifications:
    // - SPI Mode 0 (CPOL=0, CPHA=0)
    // - Max clock: 4.3 MHz
    // - MSB first
    // - 16-bit transfers
    //
    // SPI2 is on APB1 (42 MHz), prescaler 256 gives 164 kHz
    hspi2_.Instance = SPI2;
    hspi2_.Init.Mode = SPI_MODE_MASTER;
    hspi2_.Init.Direction = SPI_DIRECTION_2LINES;
    hspi2_.Init.DataSize = SPI_DATASIZE_16BIT;
    hspi2_.Init.CLKPolarity = SPI_POLARITY_LOW;   // CPOL = 0
    hspi2_.Init.CLKPhase = SPI_PHASE_1EDGE;       // CPHA = 0
    hspi2_.Init.NSS = SPI_NSS_SOFT;
    hspi2_.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;  // 42MHz/256 = 164kHz
    hspi2_.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi2_.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi2_.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi2_.Init.CRCPolynomial = 10;

    HAL_StatusTypeDef status = HAL_SPI_Init(&hspi2_);
    if (status == HAL_OK) {
        spi_initialized_ = true;
    }

    return status;
}

void MAX6675::csSelect()
{
    HAL_GPIO_WritePin(cs_port_, cs_pin_, GPIO_PIN_RESET);
}

void MAX6675::csDeselect()
{
    HAL_GPIO_WritePin(cs_port_, cs_pin_, GPIO_PIN_SET);
}

HAL_StatusTypeDef MAX6675::readRaw(uint16_t& raw_data)
{
    if (!initialized_) {
        return HAL_ERROR;
    }

    uint8_t rx_data[2];

    // Select device
    csSelect();

    // Small delay for CS setup time (100ns min, but HAL operations provide enough)
    // Read 16 bits - we send dummy data, receive actual data
    HAL_StatusTypeDef status = HAL_SPI_Receive(&hspi2_, rx_data, 2, 100);

    // Deselect device
    csDeselect();

    if (status != HAL_OK) {
        return status;
    }

    // SPI receives MSB first but stores as little-endian, swap bytes
    raw_data = (static_cast<uint16_t>(rx_data[1]) << 8) | rx_data[0];
    //raw_data = rx_data;
    last_raw_reading_ = raw_data;

    return HAL_OK;
}

HAL_StatusTypeDef MAX6675::readTemperature(float& temperature_c)
{
    uint16_t raw_data;
    HAL_StatusTypeDef status = readRaw(raw_data);

    if (status != HAL_OK) {
        return status;
    }

    // Check for open thermocouple
    if (raw_data & THERMOCOUPLE_OPEN_BIT) {
        return HAL_ERROR;
    }

    // Extract 12-bit temperature value (bits 14-3)
    // Shift right by 3 to get the 12-bit value
    uint16_t temp_raw = (raw_data >> 3) & 0x0FFF;

    // Convert to Celsius (0.25°C per LSB)
    temperature_c = static_cast<float>(temp_raw) * TEMPERATURE_RESOLUTION;

    return HAL_OK;
}

bool MAX6675::isThermocoupleConnected()
{
    uint16_t raw_data;
    if (readRaw(raw_data) != HAL_OK) {
        return false;
    }

    return (raw_data & THERMOCOUPLE_OPEN_BIT) == 0;
}
