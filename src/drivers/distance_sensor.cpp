/**
 * @file distance_sensor.cpp
 * @brief Pulse-counting distance sensor driver implementation
 */

#include "drivers/distance_sensor.hpp"

// ============================================================================
// Public API
// ============================================================================

DistanceSensor::DistanceSensor(Pin pulse_pin, TIM_TypeDef* timer,
                               uint8_t timer_af, float pulse_distance_mm)
    : pulse_pin_(pulse_pin)
    , timer_(timer)
    , timer_af_(timer_af)
    , pulse_distance_mm_(pulse_distance_mm)
    , overflow_count_(0)
{
}

HAL_StatusTypeDef DistanceSensor::init()
{
    enableGpioClock(pulse_pin_.port);
    enableTimerClock();

    // Configure GPIO as alternate function for timer input capture
    GPIO_InitTypeDef gpio_init = {};
    gpio_init.Pin = pulse_pin_.pin;
    gpio_init.Mode = GPIO_MODE_AF_PP;
    gpio_init.Pull = GPIO_PULLDOWN;
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
    gpio_init.Alternate = timer_af_;
    HAL_GPIO_Init(pulse_pin_.port, &gpio_init);

    // Configure timer in external clock mode 1 (clocked by TI1FP1)
    // Each rising edge on the input pin increments the counter in hardware.
    timer_->CR1 = 0;
    timer_->CR2 = 0;
    timer_->CNT = 0;

    // Channel 1 as input: CC1S=01 (IC1 mapped to TI1)
    // Input filter: IC1F=0011 (8 samples at fCK_INT, rejects <95ns glitches)
    timer_->CCMR1 = TIM_CCMR1_CC1S_0 | (0x3U << TIM_CCMR1_IC1F_Pos);

    // Rising edge polarity (CC1P=0, CC1NP=0)
    timer_->CCER = 0;

    // Slave mode controller:
    //   SMS[2:0] = 111  -> External Clock Mode 1 (counter clocked by trigger)
    //   TS[2:0]  = 101  -> Trigger source = TI1FP1
    timer_->SMCR = (0x7U << TIM_SMCR_SMS_Pos) | (0x5U << TIM_SMCR_TS_Pos);

    // No prescaler, count every pulse
    timer_->PSC = 0;

    // Max auto-reload (16-bit timers use lower 16 bits only)
    timer_->ARR = 0xFFFF;

    // Enable update interrupt for overflow detection
    timer_->DIER = TIM_DIER_UIE;

    // Clear any pending flags
    timer_->SR = 0;

    // Configure NVIC for overflow interrupt
    IRQn_Type irqn = getTimerIRQn();
    HAL_NVIC_SetPriority(irqn, 2, 0);
    HAL_NVIC_EnableIRQ(irqn);

    // Start counting
    timer_->CR1 = TIM_CR1_CEN;

    return HAL_OK;
}

float DistanceSensor::getDistanceMm() const
{
    return static_cast<float>(getPulseCount()) * pulse_distance_mm_;
}

uint32_t DistanceSensor::getPulseCount() const
{
    // Double-read pattern: ensures consistent overflow + counter snapshot
    // even if an overflow interrupt fires between reads.
    uint32_t overflow;
    uint16_t cnt;
    do {
        overflow = overflow_count_;
        cnt = static_cast<uint16_t>(timer_->CNT);
    } while (overflow != overflow_count_);

    return (overflow << 16) | cnt;
}

void DistanceSensor::resetDistance()
{
    timer_->CR1 &= ~TIM_CR1_CEN;
    timer_->CNT = 0;
    overflow_count_ = 0;
    timer_->SR = 0;
    timer_->CR1 |= TIM_CR1_CEN;
}

void DistanceSensor::overflowISR()
{
    if (timer_->SR & TIM_SR_UIF) {
        timer_->SR = ~TIM_SR_UIF;
        overflow_count_ = overflow_count_ + 1;
    }
}

// ============================================================================
// Peripheral initialization helpers
// ============================================================================

void DistanceSensor::enableGpioClock(GPIO_TypeDef* port)
{
    if (port == GPIOA) { __HAL_RCC_GPIOA_CLK_ENABLE(); }
    else if (port == GPIOB) { __HAL_RCC_GPIOB_CLK_ENABLE(); }
    else if (port == GPIOC) { __HAL_RCC_GPIOC_CLK_ENABLE(); }
    else if (port == GPIOD) { __HAL_RCC_GPIOD_CLK_ENABLE(); }
    else if (port == GPIOE) { __HAL_RCC_GPIOE_CLK_ENABLE(); }
    else if (port == GPIOF) { __HAL_RCC_GPIOF_CLK_ENABLE(); }
    else if (port == GPIOG) { __HAL_RCC_GPIOG_CLK_ENABLE(); }
    else if (port == GPIOH) { __HAL_RCC_GPIOH_CLK_ENABLE(); }
    else if (port == GPIOI) { __HAL_RCC_GPIOI_CLK_ENABLE(); }
}

void DistanceSensor::enableTimerClock()
{
    if (timer_ == TIM1) { __HAL_RCC_TIM1_CLK_ENABLE(); }
    else if (timer_ == TIM2) { __HAL_RCC_TIM2_CLK_ENABLE(); }
    else if (timer_ == TIM3) { __HAL_RCC_TIM3_CLK_ENABLE(); }
    else if (timer_ == TIM4) { __HAL_RCC_TIM4_CLK_ENABLE(); }
    else if (timer_ == TIM5) { __HAL_RCC_TIM5_CLK_ENABLE(); }
    else if (timer_ == TIM6) { __HAL_RCC_TIM6_CLK_ENABLE(); }
    else if (timer_ == TIM7) { __HAL_RCC_TIM7_CLK_ENABLE(); }
    else if (timer_ == TIM8) { __HAL_RCC_TIM8_CLK_ENABLE(); }
}

IRQn_Type DistanceSensor::getTimerIRQn()
{
    if (timer_ == TIM1) { return TIM1_UP_TIM10_IRQn; }
    if (timer_ == TIM2) { return TIM2_IRQn; }
    if (timer_ == TIM3) { return TIM3_IRQn; }
    if (timer_ == TIM4) { return TIM4_IRQn; }
    if (timer_ == TIM5) { return TIM5_IRQn; }
    if (timer_ == TIM6) { return TIM6_DAC_IRQn; }
    if (timer_ == TIM7) { return TIM7_IRQn; }
    if (timer_ == TIM8) { return TIM8_UP_TIM13_IRQn; }
    return TIM3_IRQn;
}
