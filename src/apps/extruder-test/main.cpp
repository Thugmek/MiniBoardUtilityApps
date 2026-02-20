/**
 * @file main.cpp
 * @brief Main entry point for Extruder Test
 */

#include <cstdio>
#include <cstdlib>
#include "stm32f4xx_hal.h"
#include "tusb.h"
#include "usb/usb_device.h"
#include "drivers/tmc2209.hpp"
#include "drivers/distance_sensor.hpp"
#include "terminal/terminal.hpp"

// Clock configuration (defined in system_clock.c)
extern "C" void SystemClock_Config(void);

TMC2209 stepper(
    {GPIOD, GPIO_PIN_4},   // step
    {GPIOD, GPIO_PIN_15},  // dir
    {GPIOD, GPIO_PIN_2},   // en
    USART2,                 // UART peripheral
    {GPIOD, GPIO_PIN_5},   // pdn_uart pin
    GPIO_AF7_USART2,        // UART alternate function
    TIM4,                   // step timer
    {GPIOE, GPIO_PIN_3}    // diag
);

DistanceSensor distSensor({GPIOB, GPIO_PIN_4}, TIM3, GPIO_AF2_TIM3);

// 100000 steps = 241.92 mm
static constexpr float STEPS_PER_MM = 100000.0f / 241.92f;

// --- Command handlers ---

static void waitForMove(float total_mm, uint32_t total_steps) {
    uint32_t last_print = 0;
    bool first_print = true;
    distSensor.resetDistance();

    while (stepper.isMoving()) {
        usb_device_task();

        uint32_t now = HAL_GetTick();
        if (now - last_print >= 200) {
            last_print = now;

            float sensor_mm = distSensor.getDistanceMm();
            uint32_t pulses = distSensor.getPulseCount();
            uint32_t remaining = stepper.stepsRemaining();
            float done_mm = static_cast<float>(total_steps - remaining) / STEPS_PER_MM;

            if (!first_print) {
                Terminal::write("\x1b[A\x1b[A");  // Move cursor up 2 lines
            }
            first_print = false;

            Terminal::printf("\rSensor: %.2f mm  (%u pulses)\x1b[K\r\n", sensor_mm, pulses);
            Terminal::printf("\rProgress: %.2f / %.2f mm\x1b[K\r\n", done_mm, total_mm);
        }

        // Abort on any keypress
        if (tud_cdc_available()) {
            char c;
            tud_cdc_read(&c, 1);
            stepper.stop();
            Terminal::write("Aborted.\r\n");
            return;
        }
    }

    if (!first_print) {
        Terminal::write("\x1b[A\x1b[A");
    }
    float sensor_mm = distSensor.getDistanceMm();
    uint32_t pulses = distSensor.getPulseCount();
    Terminal::printf("\rSensor: %.2f mm  (%u pulses)\x1b[K\r\n", sensor_mm, pulses);
    Terminal::printf("\rProgress: %.2f / %.2f mm\x1b[K\r\n", total_mm, total_mm);
    Terminal::write("Done.\r\n");
}

void cmd_move(const std::string_view* args, uint8_t) {
    float mm = strtof(args[0].data(), nullptr);
    float speed_mm = strtof(args[1].data(), nullptr);
    uint32_t steps = static_cast<uint32_t>(mm * STEPS_PER_MM);
    uint32_t speed_steps = static_cast<uint32_t>(speed_mm * STEPS_PER_MM);
    Terminal::printf("Moving %.2f mm forward at %.2f mm/s\r\n", mm, speed_mm);
    stepper.move(steps, Direction::Forward, speed_steps);
    waitForMove(mm, steps);
}

void cmd_back(const std::string_view* args, uint8_t) {
    float mm = strtof(args[0].data(), nullptr);
    float speed_mm = strtof(args[1].data(), nullptr);
    uint32_t steps = static_cast<uint32_t>(mm * STEPS_PER_MM);
    uint32_t speed_steps = static_cast<uint32_t>(speed_mm * STEPS_PER_MM);
    Terminal::printf("Moving %.2f mm backward at %.2f mm/s\r\n", mm, speed_mm);
    stepper.move(steps, Direction::Backward, speed_steps);
    waitForMove(mm, steps);
}

void cmd_stop(const std::string_view*, uint8_t) {
    stepper.stop();
    Terminal::write("Stopped.\r\n");
}

void cmd_status(const std::string_view*, uint8_t) {
    Terminal::printf("Moving: %s\r\n", stepper.isMoving() ? "yes" : "no");
}

void cmd_current(const std::string_view* args, uint8_t) {
    uint16_t run_ma = strtoul(args[0].data(), nullptr, 10);
    uint16_t hold_ma = strtoul(args[1].data(), nullptr, 10);
    stepper.setMotorCurrent(run_ma, hold_ma);
    Terminal::printf("Current set: run=%u mA, hold=%u mA\r\n", run_ma, hold_ma);
}

void cmd_microstep(const std::string_view* args, uint8_t) {
    uint16_t ms = strtoul(args[0].data(), nullptr, 10);
    stepper.setMicrosteps(ms);
    Terminal::printf("Microsteps set to 1/%u\r\n", ms);
}

void cmd_distance(const std::string_view* args, uint8_t argc) {
    uint32_t interval_ms = 500;
    if (argc > 0) {
        interval_ms = strtoul(args[0].data(), nullptr, 10);
    }

    distSensor.resetDistance();
    Terminal::printf("Reading distance every %u ms (press any key to stop)\r\n", interval_ms);

    uint32_t last_print = 0;
    while (true) {
        usb_device_task();

        uint32_t now = HAL_GetTick();
        if (now - last_print >= interval_ms) {
            last_print = now;
            float mm = distSensor.getDistanceMm();
            uint32_t pulses = distSensor.getPulseCount();
            Terminal::printf("\rDistance: %.2f mm  (%u pulses)\x1b[K", mm, pulses);
        }

        if (tud_cdc_available()) {
            char c;
            tud_cdc_read(&c, 1);
            Terminal::write("\r\n");
            return;
        }
    }
}

// --- Command definitions ---

static const CommandParam move_params[] = {
    {"mm", "Distance in mm", true, nullptr},
    {"speed", "Speed in mm/s", false, "10"},
};

static const CommandParam back_params[] = {
    {"mm", "Distance in mm", true, nullptr},
    {"speed", "Speed in mm/s", false, "10"},
};

static const CommandParam current_params[] = {
    {"run_ma", "Run current in mA", true, nullptr},
    {"hold_ma", "Hold current in mA", false, "400"},
};

static const CommandParam microstep_params[] = {
    {"value", "Microstep divisor (1,2,4,8,16,32,64,128,256)", true, nullptr},
};

static const Command commands[] = {
    {"retract",   "Move stepper forward",  cmd_move,      move_params,      2},
    {"extrude",   "Move stepper backward", cmd_back,      back_params,      2},
    {"current",   "Set motor current",     cmd_current,   current_params,   2},
    {"microstep", "Set microstepping",     cmd_microstep, microstep_params, 1},
};

Terminal terminal(commands, sizeof(commands) / sizeof(commands[0]));

int main() {
    HAL_Init();
    SystemClock_Config();
    usb_device_init();
    stepper.init();
    stepper.setMotorCurrent(1000, 200);
    stepper.setMicrosteps(16);
    stepper.enable();
    distSensor.init();

    while (true) {
        usb_device_task();
        terminal.process();
    }

    return 0;
}

extern "C" {

uint32_t board_millis(void) {
    return HAL_GetTick();
}

void SysTick_Handler(void) {
    HAL_IncTick();
}

void TIM3_IRQHandler(void) {
    distSensor.overflowISR();
}

void TIM4_IRQHandler(void) {
    stepper.stepISR();
}

void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    (void)itf;
    (void)dtr;
    (void)rts;
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* p_line_coding) {
    (void)itf;
    (void)p_line_coding;
}

} // extern "C"
