/**
 * @file tmc2209.cpp
 * @brief TMC2209 Stepper Motor Driver Implementation
 */

#include "tmc2209.hpp"
#include <cmath>

// TMC2209 register addresses
static constexpr uint8_t REG_GCONF = 0x00;
static constexpr uint8_t REG_IHOLD_IRUN = 0x10;
static constexpr uint8_t REG_CHOPCONF = 0x6C;

// GCONF bits
static constexpr uint32_t GCONF_PDN_DISABLE = (1UL << 6);
static constexpr uint32_t GCONF_MSTEP_REG_SELECT = (1UL << 7);

// UART protocol
static constexpr uint8_t SYNC_BYTE = 0x05;
static constexpr uint8_t WRITE_FLAG = 0x80;

// V_FS for current calculation (internal reference voltage)
static constexpr float V_FS = 0.325f;

TMC2209::TMC2209(Pin step, Pin dir, Pin en,
                 USART_TypeDef* uart, Pin pdn_uart, uint8_t uart_af,
                 TIM_TypeDef* step_timer,
                 Pin diag,
                 float r_sense)
    : step_(step)
    , dir_(dir)
    , en_(en)
    , pdn_uart_(pdn_uart)
    , diag_(diag)
    , uart_af_(uart_af)
    , r_sense_(r_sense)
    , uart_instance_(uart)
    , step_timer_(step_timer)
    , huart_{}
    , htim_{}
    , slave_addr_(0)
    , initialized_(false)
    , steps_remaining_(0)
    , step_pin_high_(false)
{
}

// ============================================================================
// Public API
// ============================================================================

HAL_StatusTypeDef TMC2209::init(uint8_t slave_addr, uint32_t baud_rate)
{
    if (initialized_) {
        return HAL_OK;
    }

    slave_addr_ = slave_addr;

    initGpio();

    HAL_StatusTypeDef status = initUart(baud_rate);
    if (status != HAL_OK) {
        return status;
    }

    // Initialize timer peripheral (configured but not started)
    enableTimerClock();
    htim_.Instance = step_timer_;
    htim_.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim_.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim_.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    htim_.Init.Prescaler = 0;
    htim_.Init.Period = 0xFFFF;
    HAL_TIM_Base_Init(&htim_);

    HAL_NVIC_SetPriority(getTimerIRQn(), 2, 0);
    HAL_NVIC_EnableIRQ(getTimerIRQn());

    // Motor disabled initially (EN high = disabled)
    disable();

    // Enable UART control and MRES-based microstep configuration
    status = writeRegister(REG_GCONF, GCONF_PDN_DISABLE | GCONF_MSTEP_REG_SELECT);
    if (status != HAL_OK) {
        return status;
    }

    initialized_ = true;
    return HAL_OK;
}

HAL_StatusTypeDef TMC2209::setMotorCurrent(uint16_t run_ma, uint16_t hold_ma)
{
    // I_RMS = (CS + 1) / 32 * V_FS / (R_sense * sqrt(2))
    // Solving for CS: CS = I_RMS * R_sense * sqrt(2) * 32 / V_FS - 1
    auto calc_cs = [this](uint16_t current_ma) -> uint8_t {
        float cs = current_ma / 1000.0f * r_sense_ * 1.41421356f * 32.0f / V_FS - 1.0f;
        int32_t cs_int = static_cast<int32_t>(roundf(cs));
        if (cs_int < 0) cs_int = 0;
        if (cs_int > 31) cs_int = 31;
        return static_cast<uint8_t>(cs_int);
    };

    uint8_t irun = calc_cs(run_ma);
    uint8_t ihold = calc_cs(hold_ma);

    // IHOLD_IRUN register: IHOLDDELAY[19:16] | IRUN[12:8] | IHOLD[4:0]
    uint32_t value = (static_cast<uint32_t>(6) << 16) |   // IHOLDDELAY = 6
                     (static_cast<uint32_t>(irun) << 8) |
                     static_cast<uint32_t>(ihold);

    return writeRegister(REG_IHOLD_IRUN, value);
}

HAL_StatusTypeDef TMC2209::setMicrosteps(uint16_t microsteps)
{
    // MRES field in CHOPCONF bits [27:24]
    // 256->0, 128->1, 64->2, 32->3, 16->4, 8->5, 4->6, 2->7, 1->8
    uint8_t mres;
    switch (microsteps) {
        case 256: mres = 0; break;
        case 128: mres = 1; break;
        case 64:  mres = 2; break;
        case 32:  mres = 3; break;
        case 16:  mres = 4; break;
        case 8:   mres = 5; break;
        case 4:   mres = 6; break;
        case 2:   mres = 7; break;
        case 1:   mres = 8; break;
        default:  return HAL_ERROR;
    }

    // Read-modify-write to preserve other CHOPCONF settings
    uint32_t chopconf;
    HAL_StatusTypeDef status = readRegister(REG_CHOPCONF, chopconf);
    if (status != HAL_OK) {
        return status;
    }

    chopconf &= ~(0x0FUL << 24);  // Clear MRES field
    chopconf |= (static_cast<uint32_t>(mres) << 24);

    return writeRegister(REG_CHOPCONF, chopconf);
}

void TMC2209::move(uint32_t steps, Direction dir, uint32_t speed_steps_per_sec)
{
    if (steps == 0 || speed_steps_per_sec == 0) {
        return;
    }

    stop();

    // Set direction
    HAL_GPIO_WritePin(dir_.port, dir_.pin,
        dir == Direction::Forward ? GPIO_PIN_SET : GPIO_PIN_RESET);

    steps_remaining_ = steps;
    step_pin_high_ = false;

    // Calculate timer prescaler and period
    // Two interrupts per step: rising edge + falling edge
    uint32_t timer_clk = getTimerClockFreq();
    uint32_t target_freq = speed_steps_per_sec * 2;
    uint32_t total_counts = timer_clk / target_freq;
    uint32_t prescaler = total_counts / 65536 + 1;
    uint32_t period = total_counts / prescaler;
    if (period > 0) {
        period -= 1;
    }

    // Re-initialize timer with new timing parameters
    htim_.Init.Prescaler = prescaler - 1;
    htim_.Init.Period = period;
    htim_.State = HAL_TIM_STATE_RESET;
    HAL_TIM_Base_Init(&htim_);

    __HAL_TIM_CLEAR_FLAG(&htim_, TIM_FLAG_UPDATE);
    HAL_TIM_Base_Start_IT(&htim_);
}

bool TMC2209::isMoving() const
{
    return steps_remaining_ > 0;
}

void TMC2209::stop()
{
    HAL_TIM_Base_Stop_IT(&htim_);
    steps_remaining_ = 0;
    step_pin_high_ = false;
    HAL_GPIO_WritePin(step_.port, step_.pin, GPIO_PIN_RESET);
}

void TMC2209::enable()
{
    HAL_GPIO_WritePin(en_.port, en_.pin, GPIO_PIN_RESET);  // Active low
}

void TMC2209::disable()
{
    HAL_GPIO_WritePin(en_.port, en_.pin, GPIO_PIN_SET);
}

void TMC2209::stepISR()
{
    if (__HAL_TIM_GET_FLAG(&htim_, TIM_FLAG_UPDATE) == RESET) {
        return;
    }
    __HAL_TIM_CLEAR_IT(&htim_, TIM_IT_UPDATE);

    if (steps_remaining_ == 0) {
        HAL_TIM_Base_Stop_IT(&htim_);
        return;
    }

    if (step_pin_high_) {
        // Falling edge: complete one step
        HAL_GPIO_WritePin(step_.port, step_.pin, GPIO_PIN_RESET);
        step_pin_high_ = false;
        steps_remaining_ = steps_remaining_ - 1;
    } else {
        // Rising edge: begin step pulse
        HAL_GPIO_WritePin(step_.port, step_.pin, GPIO_PIN_SET);
        step_pin_high_ = true;
    }
}

// ============================================================================
// GPIO initialization
// ============================================================================

void TMC2209::enableGpioClock(GPIO_TypeDef* port)
{
    if (port == GPIOA) {
        __HAL_RCC_GPIOA_CLK_ENABLE();
    } else if (port == GPIOB) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
    } else if (port == GPIOC) {
        __HAL_RCC_GPIOC_CLK_ENABLE();
    } else if (port == GPIOD) {
        __HAL_RCC_GPIOD_CLK_ENABLE();
    } else if (port == GPIOE) {
        __HAL_RCC_GPIOE_CLK_ENABLE();
    } else if (port == GPIOF) {
        __HAL_RCC_GPIOF_CLK_ENABLE();
    } else if (port == GPIOG) {
        __HAL_RCC_GPIOG_CLK_ENABLE();
    } else if (port == GPIOH) {
        __HAL_RCC_GPIOH_CLK_ENABLE();
    } else if (port == GPIOI) {
        __HAL_RCC_GPIOI_CLK_ENABLE();
    }
}

void TMC2209::initGpio()
{
    enableGpioClock(step_.port);
    enableGpioClock(dir_.port);
    enableGpioClock(en_.port);
    enableGpioClock(pdn_uart_.port);
    enableGpioClock(diag_.port);

    GPIO_InitTypeDef gpio_init = {};

    // STEP pin: push-pull output, initially low
    gpio_init.Pin = step_.pin;
    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(step_.port, &gpio_init);
    HAL_GPIO_WritePin(step_.port, step_.pin, GPIO_PIN_RESET);

    // DIR pin: push-pull output
    gpio_init.Pin = dir_.pin;
    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(dir_.port, &gpio_init);

    // EN pin: push-pull output (active low, start high = disabled)
    gpio_init.Pin = en_.pin;
    gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pull = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(en_.port, &gpio_init);
    HAL_GPIO_WritePin(en_.port, en_.pin, GPIO_PIN_SET);

    // PDN_UART pin: AF open-drain for half-duplex UART
    gpio_init.Pin = pdn_uart_.pin;
    gpio_init.Mode = GPIO_MODE_AF_OD;
    gpio_init.Pull = GPIO_PULLUP;
    gpio_init.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio_init.Alternate = uart_af_;
    HAL_GPIO_Init(pdn_uart_.port, &gpio_init);

    // DIAG pin: input with pull-down (active high diagnostic output)
    gpio_init.Pin = diag_.pin;
    gpio_init.Mode = GPIO_MODE_INPUT;
    gpio_init.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(diag_.port, &gpio_init);
}

// ============================================================================
// UART communication
// ============================================================================

void TMC2209::enableUartClock()
{
    if (uart_instance_ == USART1) {
        __HAL_RCC_USART1_CLK_ENABLE();
    } else if (uart_instance_ == USART2) {
        __HAL_RCC_USART2_CLK_ENABLE();
    } else if (uart_instance_ == USART3) {
        __HAL_RCC_USART3_CLK_ENABLE();
    } else if (uart_instance_ == UART4) {
        __HAL_RCC_UART4_CLK_ENABLE();
    } else if (uart_instance_ == UART5) {
        __HAL_RCC_UART5_CLK_ENABLE();
    } else if (uart_instance_ == USART6) {
        __HAL_RCC_USART6_CLK_ENABLE();
    }
}

HAL_StatusTypeDef TMC2209::initUart(uint32_t baud_rate)
{
    enableUartClock();

    huart_.Instance = uart_instance_;
    huart_.Init.BaudRate = baud_rate;
    huart_.Init.WordLength = UART_WORDLENGTH_8B;
    huart_.Init.StopBits = UART_STOPBITS_1;
    huart_.Init.Parity = UART_PARITY_NONE;
    huart_.Init.Mode = UART_MODE_TX_RX;
    huart_.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart_.Init.OverSampling = UART_OVERSAMPLING_16;

    return HAL_HalfDuplex_Init(&huart_);
}

uint8_t TMC2209::calcCRC(const uint8_t* data, uint8_t len)
{
    // CRC8 with polynomial 0x07 (x^8 + x^2 + x + 1), LSB-first processing
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; i++) {
        uint8_t byte = data[i];
        for (uint8_t j = 0; j < 8; j++) {
            if ((crc >> 7) ^ (byte & 0x01)) {
                crc = (crc << 1) ^ 0x07;
            } else {
                crc = crc << 1;
            }
            byte >>= 1;
        }
    }
    return crc;
}

HAL_StatusTypeDef TMC2209::writeRegister(uint8_t reg, uint32_t value)
{
    // Write datagram: [sync][addr][reg|0x80][data3][data2][data1][data0][CRC]
    uint8_t datagram[8];
    datagram[0] = SYNC_BYTE;
    datagram[1] = slave_addr_;
    datagram[2] = reg | WRITE_FLAG;
    datagram[3] = (value >> 24) & 0xFF;
    datagram[4] = (value >> 16) & 0xFF;
    datagram[5] = (value >> 8) & 0xFF;
    datagram[6] = value & 0xFF;
    datagram[7] = calcCRC(datagram, 7);

    HAL_HalfDuplex_EnableTransmitter(&huart_);
    return HAL_UART_Transmit(&huart_, datagram, 8, 100);
}

HAL_StatusTypeDef TMC2209::readRegister(uint8_t reg, uint32_t& value)
{
    // Read request: [sync][addr][reg][CRC]
    uint8_t request[4];
    request[0] = SYNC_BYTE;
    request[1] = slave_addr_;
    request[2] = reg;
    request[3] = calcCRC(request, 3);

    HAL_HalfDuplex_EnableTransmitter(&huart_);
    HAL_StatusTypeDef status = HAL_UART_Transmit(&huart_, request, 4, 100);
    if (status != HAL_OK) {
        return status;
    }

    // Switch to receiver and read 8-byte reply
    HAL_HalfDuplex_EnableReceiver(&huart_);
    uint8_t reply[8];
    status = HAL_UART_Receive(&huart_, reply, 8, 25);
    HAL_HalfDuplex_EnableTransmitter(&huart_);

    if (status != HAL_OK) {
        return status;
    }

    // Verify CRC
    if (reply[7] != calcCRC(reply, 7)) {
        return HAL_ERROR;
    }

    // Extract 32-bit data (big-endian)
    value = (static_cast<uint32_t>(reply[3]) << 24) |
            (static_cast<uint32_t>(reply[4]) << 16) |
            (static_cast<uint32_t>(reply[5]) << 8) |
            static_cast<uint32_t>(reply[6]);

    return HAL_OK;
}

// ============================================================================
// Timer configuration
// ============================================================================

void TMC2209::enableTimerClock()
{
    if (step_timer_ == TIM1) { __HAL_RCC_TIM1_CLK_ENABLE(); }
    else if (step_timer_ == TIM2) { __HAL_RCC_TIM2_CLK_ENABLE(); }
    else if (step_timer_ == TIM3) { __HAL_RCC_TIM3_CLK_ENABLE(); }
    else if (step_timer_ == TIM4) { __HAL_RCC_TIM4_CLK_ENABLE(); }
    else if (step_timer_ == TIM5) { __HAL_RCC_TIM5_CLK_ENABLE(); }
    else if (step_timer_ == TIM6) { __HAL_RCC_TIM6_CLK_ENABLE(); }
    else if (step_timer_ == TIM7) { __HAL_RCC_TIM7_CLK_ENABLE(); }
    else if (step_timer_ == TIM8) { __HAL_RCC_TIM8_CLK_ENABLE(); }
}

bool TMC2209::isAPB1Timer()
{
    // APB1 timers: TIM2-7, TIM12-14
    // APB2 timers: TIM1, TIM8-11
    return step_timer_ == TIM2 || step_timer_ == TIM3 ||
           step_timer_ == TIM4 || step_timer_ == TIM5 ||
           step_timer_ == TIM6 || step_timer_ == TIM7 ||
           step_timer_ == TIM12 || step_timer_ == TIM13 ||
           step_timer_ == TIM14;
}

uint32_t TMC2209::getTimerClockFreq()
{
    // Timer clock = 2 * APBx clock when APBx prescaler > 1
    // For STM32F4 at 168 MHz: APB1 timers = 84 MHz, APB2 timers = 168 MHz
    RCC_ClkInitTypeDef clk_config;
    uint32_t flash_latency;
    HAL_RCC_GetClockConfig(&clk_config, &flash_latency);

    if (isAPB1Timer()) {
        uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();
        return (clk_config.APB1CLKDivider == RCC_HCLK_DIV1) ? pclk1 : pclk1 * 2;
    } else {
        uint32_t pclk2 = HAL_RCC_GetPCLK2Freq();
        return (clk_config.APB2CLKDivider == RCC_HCLK_DIV1) ? pclk2 : pclk2 * 2;
    }
}

IRQn_Type TMC2209::getTimerIRQn()
{
    if (step_timer_ == TIM1) { return TIM1_UP_TIM10_IRQn; }
    if (step_timer_ == TIM2) { return TIM2_IRQn; }
    if (step_timer_ == TIM3) { return TIM3_IRQn; }
    if (step_timer_ == TIM4) { return TIM4_IRQn; }
    if (step_timer_ == TIM5) { return TIM5_IRQn; }
    if (step_timer_ == TIM6) { return TIM6_DAC_IRQn; }
    if (step_timer_ == TIM7) { return TIM7_IRQn; }
    if (step_timer_ == TIM8) { return TIM8_UP_TIM13_IRQn; }
    return TIM2_IRQn;  // Fallback (should not reach here)
}
