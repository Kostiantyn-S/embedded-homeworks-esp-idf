#pragma once

#include "driver/gpio.h"

/* Servo config */
constexpr static gpio_num_t SERVO_GPIO = GPIO_NUM_4;

constexpr static ledc_timer_t LEDC_TIMER = LEDC_TIMER_0;
constexpr static ledc_mode_t LEDC_MODE = LEDC_LOW_SPEED_MODE;
constexpr static ledc_channel_t LEDC_CHANNEL = LEDC_CHANNEL_0;
constexpr static ledc_timer_bit_t LEDC_DUTY_RES = LEDC_TIMER_14_BIT;

constexpr static int SERVO_MAX_DUTY = (1u << 14);
constexpr static int SERVO_PERIOD_US = 20000u;

constexpr static int SERVO_MIN_US = 400;
constexpr static int SERVO_MAX_US = 2600;
constexpr static float SERVO_MAX_DEGREES = 180.0f;

constexpr static float STEP_DEGREES = 5.0f;
constexpr static float STEP_DEGREES_LOW = 2.5f;

/* Encoder config */
constexpr static gpio_num_t ENCODER_GPIO_A = GPIO_NUM_9;
constexpr static gpio_num_t ENCODER_GPIO_B = GPIO_NUM_10;
constexpr static gpio_num_t ENCODER_GPIO_SW = GPIO_NUM_11;

constexpr static int PCNT_HIGH_LIMIT = 1000;
constexpr static int PCNT_LOW_LIMIT = -1000;

constexpr static int PULSES_PER_DETENT = 4;
constexpr static int DETENTS_PER_REV = 20;
constexpr static int STEPS_PER_REV = (PULSES_PER_DETENT * DETENTS_PER_REV);

constexpr static int LONG_PRESS_MS = 800;
/* ------------------------------- */  

constexpr static gpio_num_t BUZZER_GPIO = GPIO_NUM_16;
constexpr static ledc_timer_t BUZZER_LEDC_TIMER = LEDC_TIMER_1;
constexpr static ledc_channel_t BUZZER_LEDC_CHANNEL = LEDC_CHANNEL_1;

constexpr static int MAIN_LOOP_PERIOD_MS = 100;