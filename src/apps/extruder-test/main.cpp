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
    TIM3,                   // step timer
    {GPIOE, GPIO_PIN_3}    // diag
);

// --- Command handlers ---

static void waitForMove(uint32_t total_steps) {
    uint32_t last_print = 0;

    while (stepper.isMoving()) {
        usb_device_task();

        uint32_t now = HAL_GetTick();
        if (now - last_print >= 200) {
            last_print = now;
            uint32_t remaining = stepper.stepsRemaining();
            uint32_t done = total_steps - remaining;
            uint32_t pct = (done * 100) / total_steps;
            Terminal::printf("\rProgress: %u%% (%u/%u steps)\x1b[K", pct, done, total_steps);
        }

        // Abort on any keypress
        if (tud_cdc_available()) {
            char c;
            tud_cdc_read(&c, 1);
            stepper.stop();
            Terminal::write("\r\nAborted.\r\n");
            return;
        }
    }

    Terminal::printf("\rProgress: 100%% (%u/%u steps)\x1b[K\r\n", total_steps, total_steps);
    Terminal::write("Done.\r\n");
}

void cmd_move(const std::string_view* args, uint8_t) {
    uint32_t steps = strtoul(args[0].data(), nullptr, 10);
    uint32_t speed = strtoul(args[1].data(), nullptr, 10);
    Terminal::printf("Moving %u steps forward at %u steps/s\r\n", steps, speed);
    stepper.move(steps, Direction::Forward, speed);
    waitForMove(steps);
}

void cmd_back(const std::string_view* args, uint8_t) {
    uint32_t steps = strtoul(args[0].data(), nullptr, 10);
    uint32_t speed = strtoul(args[1].data(), nullptr, 10);
    Terminal::printf("Moving %u steps backward at %u steps/s\r\n", steps, speed);
    stepper.move(steps, Direction::Backward, speed);
    waitForMove(steps);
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

// --- Command definitions ---

static const CommandParam move_params[] = {
    {"steps", "Number of steps", true, nullptr},
    {"speed", "Steps per second", false, "1000"},
};

static const CommandParam back_params[] = {
    {"steps", "Number of steps", true, nullptr},
    {"speed", "Steps per second", false, "1000"},
};

static const CommandParam current_params[] = {
    {"run_ma", "Run current in mA", true, nullptr},
    {"hold_ma", "Hold current in mA", false, "400"},
};

static const CommandParam microstep_params[] = {
    {"value", "Microstep divisor (1,2,4,8,16,32,64,128,256)", true, nullptr},
};

static const Command commands[] = {
    {"move",      "Move stepper forward",  cmd_move,      move_params,      2},
    {"back",      "Move stepper backward", cmd_back,      back_params,      2},
    {"stop",      "Stop stepper",          cmd_stop,      nullptr,          0},
    {"status",    "Show stepper status",   cmd_status,    nullptr,          0},
    {"current",   "Set motor current",     cmd_current,   current_params,   2},
    {"microstep", "Set microstepping",     cmd_microstep, microstep_params, 1},
};

Terminal terminal(commands, sizeof(commands) / sizeof(commands[0]));

int main() {
    HAL_Init();
    SystemClock_Config();
    usb_device_init();
    stepper.init();
    stepper.setMotorCurrent(800, 400);
    stepper.setMicrosteps(16);
    stepper.enable();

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
