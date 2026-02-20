/**
 * @file distance_sensor.hpp
 * @brief Pulse-counting distance sensor driver using timer external clock mode
 *
 * Counts pulses on a GPIO pin using a timer in external clock mode 1
 * (slave mode triggered by TI1FP1). The timer counter increments in hardware
 * on each rising edge with zero CPU load. An overflow interrupt extends the
 * 16-bit counter to 32-bit range.
 *
 * Pin mapping (timer CH1 alternate function required):
 *   PB4 -> TIM3_CH1 (AF2)
 *
 * Usage:
 *   DistanceSensor sensor({GPIOB, GPIO_PIN_4}, TIM3, GPIO_AF2_TIM3);
 *   sensor.init();
 *
 *   // Wire ISR in extern "C" block:
 *   extern "C" void TIM3_IRQHandler(void) { sensor.overflowISR(); }
 *
 *   float mm = sensor.getDistanceMm();
 */

#ifndef DISTANCE_SENSOR_HPP
#define DISTANCE_SENSOR_HPP

#include "stm32f4xx_hal.h"
#include "drivers/tmc2209.hpp"

class DistanceSensor {
public:
    /**
     * @brief Construct a distance sensor driver
     * @param pulse_pin GPIO pin receiving sensor pulses
     * @param timer Timer peripheral (CH1 must be mapped to pulse_pin)
     * @param timer_af Alternate function for the timer channel (e.g., GPIO_AF2_TIM3)
     * @param pulse_distance_mm Distance per pulse in millimeters (default: 2.88)
     */
    DistanceSensor(Pin pulse_pin, TIM_TypeDef* timer, uint8_t timer_af,
                   float pulse_distance_mm = 2.88f);

    /**
     * @brief Initialize GPIO and timer peripherals
     * @return HAL_OK on success
     */
    HAL_StatusTypeDef init();

    /**
     * @brief Get total distance traveled in millimeters
     * @return Distance in mm
     */
    float getDistanceMm() const;

    /**
     * @brief Get total pulse count (32-bit extended)
     * @return Number of pulses counted
     */
    uint32_t getPulseCount() const;

    /**
     * @brief Reset distance counter to zero
     */
    void resetDistance();

    /**
     * @brief Timer overflow ISR. Must be called from the timer's IRQ handler.
     */
    void overflowISR();

private:
    Pin pulse_pin_;
    TIM_TypeDef* timer_;
    uint8_t timer_af_;
    float pulse_distance_mm_;
    volatile uint32_t overflow_count_;

    static void enableGpioClock(GPIO_TypeDef* port);
    void enableTimerClock();
    IRQn_Type getTimerIRQn();
};

#endif // DISTANCE_SENSOR_HPP
