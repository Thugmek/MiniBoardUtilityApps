/**
 * @file tmc2209.hpp
 * @brief TMC2209 Stepper Motor Driver
 *
 * Driver for TMC2209 stepper motor driver IC with UART-based configuration
 * and timer interrupt driven non-blocking step pulse generation.
 *
 * UART: STM32 half-duplex single-wire on PDN_UART pin
 * Step: Timer update interrupt toggles STEP pin
 */

#ifndef TMC2209_HPP
#define TMC2209_HPP

#include "stm32f4xx_hal.h"

struct Pin {
    GPIO_TypeDef* port;
    uint16_t pin;
};

enum class Direction { Forward, Backward };

class TMC2209 {
public:
    /**
     * @brief Construct a TMC2209 driver instance
     * @param step GPIO pin for step pulse output
     * @param dir GPIO pin for direction control
     * @param en GPIO pin for enable (active low)
     * @param uart USART peripheral instance (e.g., USART3)
     * @param pdn_uart GPIO pin connected to TMC2209 PDN_UART
     * @param uart_af Alternate function number (e.g., GPIO_AF7_USART3)
     * @param step_timer Timer peripheral for step pulse generation (e.g., TIM3)
     * @param diag GPIO pin for diagnostic output (active high)
     * @param r_sense Sense resistor value in ohms (default 0.22)
     */
    TMC2209(Pin step, Pin dir, Pin en,
            USART_TypeDef* uart, Pin pdn_uart, uint8_t uart_af,
            TIM_TypeDef* step_timer,
            Pin diag,
            float r_sense = 0.22f);

    /**
     * @brief Initialize the TMC2209 driver
     *
     * Configures GPIO pins, UART in half-duplex mode, timer peripheral,
     * and writes GCONF to enable UART control and MRES-based microstep config.
     *
     * @param slave_addr TMC2209 slave address (0-3, set by MS1/MS2 pins)
     * @param baud_rate UART baud rate (default 115200)
     * @return HAL_OK on success, HAL_ERROR on failure
     */
    HAL_StatusTypeDef init(uint8_t slave_addr = 0, uint32_t baud_rate = 115200);

    /**
     * @brief Set motor run and hold current via IHOLD_IRUN register
     * @param run_ma RMS current in milliamps while stepping
     * @param hold_ma RMS current in milliamps while holding position
     * @return HAL_OK on success, HAL_ERROR on UART failure
     */
    HAL_StatusTypeDef setMotorCurrent(uint16_t run_ma, uint16_t hold_ma);

    /**
     * @brief Set microstep resolution via CHOPCONF MRES field
     * @param microsteps Microstep setting: 1, 2, 4, 8, 16, 32, 64, 128, or 256
     * @return HAL_OK on success, HAL_ERROR on invalid value or UART failure
     */
    HAL_StatusTypeDef setMicrosteps(uint16_t microsteps);

    /**
     * @brief Start a non-blocking movement (timer ISR driven)
     * @param steps Number of step pulses to generate
     * @param dir Movement direction
     * @param speed_steps_per_sec Step pulse frequency in Hz
     */
    void move(uint32_t steps, Direction dir, uint32_t speed_steps_per_sec);

    /**
     * @brief Check if a movement is in progress
     * @return true if steps remain, false if idle
     */
    bool isMoving() const;

    /**
     * @brief Get remaining step count for the current movement
     * @return number of steps still to be generated, 0 if idle
     */
    uint32_t stepsRemaining() const { return steps_remaining_; }

    /**
     * @brief Stop any ongoing movement immediately
     */
    void stop();

    /**
     * @brief Enable the motor driver (EN pin low)
     */
    void enable();

    /**
     * @brief Disable the motor driver (EN pin high)
     */
    void disable();

    /**
     * @brief Timer update interrupt handler
     *
     * Call this from the appropriate TIMx_IRQHandler. Handles flag
     * checking, STEP pin toggling, and step counting internally.
     */
    void stepISR();

private:
    // Pin configuration
    Pin step_;
    Pin dir_;
    Pin en_;
    Pin pdn_uart_;
    Pin diag_;
    uint8_t uart_af_;
    float r_sense_;

    // Peripheral instances
    USART_TypeDef* uart_instance_;
    TIM_TypeDef* step_timer_;

    // HAL handles
    UART_HandleTypeDef huart_;
    TIM_HandleTypeDef htim_;

    // State
    uint8_t slave_addr_;
    bool initialized_;
    volatile uint32_t steps_remaining_;
    volatile bool step_pin_high_;

    // GPIO
    static void enableGpioClock(GPIO_TypeDef* port);
    void initGpio();

    // UART
    void enableUartClock();
    HAL_StatusTypeDef initUart(uint32_t baud_rate);
    HAL_StatusTypeDef writeRegister(uint8_t reg, uint32_t value);
    HAL_StatusTypeDef readRegister(uint8_t reg, uint32_t& value);
    static uint8_t calcCRC(const uint8_t* data, uint8_t len);

    // Timer
    void enableTimerClock();
    uint32_t getTimerClockFreq();
    IRQn_Type getTimerIRQn();
    bool isAPB1Timer();
};

#endif // TMC2209_HPP
