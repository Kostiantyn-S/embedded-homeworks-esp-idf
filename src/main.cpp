#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "esp_timer.h"
#include "driver/pulse_cnt.h"
#include <esp_err.h>
#include <driver/ledc.h>
#include <esp_log.h>

#include "config.h"

static const char *TAG = "ENCODER";
static pcnt_unit_handle_t pcnt_unit = NULL;

static float current_servo_angle = 90.0f;
static bool low_mode = false;
static int last_detent_count = 0;

static bool prev_sw_state = true;
static int64_t press_start_time = 0;
static bool long_press_handled = false;

static void encoder_init(void) {
    pcnt_unit_config_t unit_config = {};
    unit_config.high_limit  = PCNT_HIGH_LIMIT;
    unit_config.low_limit   = PCNT_LOW_LIMIT;
    unit_config.flags.accum_count = true;
    ESP_ERROR_CHECK(pcnt_new_unit(&unit_config, &pcnt_unit));

    pcnt_glitch_filter_config_t glitch_filter_config = {};
    glitch_filter_config.max_glitch_ns = 1000;
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(pcnt_unit, &glitch_filter_config));

    pcnt_chan_config_t channel_a_config = {};
    channel_a_config.edge_gpio_num  = ENCODER_GPIO_A;
    channel_a_config.level_gpio_num = ENCODER_GPIO_B;
    pcnt_channel_handle_t channel_a = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(pcnt_unit, &channel_a_config, &channel_a));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(channel_a, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(channel_a, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));

    pcnt_chan_config_t channel_b_config = {};
    channel_b_config.edge_gpio_num  = ENCODER_GPIO_B;
    channel_b_config.level_gpio_num = ENCODER_GPIO_A;
    pcnt_channel_handle_t channel_b = NULL;
    ESP_ERROR_CHECK(pcnt_new_channel(pcnt_unit, &channel_b_config, &channel_b));
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(channel_b, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE));
    ESP_ERROR_CHECK(pcnt_channel_set_level_action(channel_b, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE));

    ESP_ERROR_CHECK(pcnt_unit_add_watch_point(pcnt_unit, PCNT_HIGH_LIMIT));
    ESP_ERROR_CHECK(pcnt_unit_add_watch_point(pcnt_unit, PCNT_LOW_LIMIT));
    ESP_ERROR_CHECK(pcnt_unit_enable(pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(pcnt_unit));
    ESP_ERROR_CHECK(pcnt_unit_start(pcnt_unit));

    gpio_config_t sw_config = {};
    sw_config.pin_bit_mask = (1ULL << ENCODER_GPIO_SW);
    sw_config.mode         = GPIO_MODE_INPUT;
    sw_config.pull_up_en   = GPIO_PULLUP_ENABLE;
    sw_config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    sw_config.intr_type    = GPIO_INTR_DISABLE;
    ESP_ERROR_CHECK(gpio_config(&sw_config));

    ESP_LOGI(TAG, "PCNT X4 готовий. A=%d B=%d SW=%d, %d кроків на оберт", ENCODER_GPIO_A, ENCODER_GPIO_B, ENCODER_GPIO_SW, STEPS_PER_REV);
}

static void servo_init(void) {
    ledc_timer_config_t timer_config = {};
    timer_config.speed_mode = LEDC_MODE;
    timer_config.timer_num = LEDC_TIMER;
    timer_config.duty_resolution = LEDC_DUTY_RES;
    timer_config.freq_hz = 50;
    timer_config.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    ledc_channel_config_t c = {};
    c.gpio_num = SERVO_GPIO;
    c.speed_mode = LEDC_MODE;
    c.channel = LEDC_CHANNEL;
    c.timer_sel = LEDC_TIMER;
    c.duty = 0;
    c.hpoint = 0;
    ESP_ERROR_CHECK(ledc_channel_config(&c));
}

static void buzzer_init(void) {
    ledc_timer_config_t t = {};
    t.speed_mode = LEDC_MODE;
    t.duty_resolution = LEDC_DUTY_RES;
    t.timer_num = BUZZER_LEDC_TIMER;
    t.freq_hz = 2700;
    t.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&t));

    ledc_channel_config_t c = {};
    c.gpio_num = BUZZER_GPIO;
    c.speed_mode = LEDC_MODE;
    c.channel = BUZZER_LEDC_CHANNEL;
    c.timer_sel = BUZZER_LEDC_TIMER;
    c.duty = 0;
    c.hpoint = 0;
    ESP_ERROR_CHECK(ledc_channel_config(&c));
}

static void tone_on(void) {
    ledc_set_freq(LEDC_MODE, BUZZER_LEDC_TIMER, 3000);
    ledc_set_duty(LEDC_MODE, BUZZER_LEDC_CHANNEL, 512);
    ledc_update_duty(LEDC_MODE, BUZZER_LEDC_CHANNEL);
}

static void tone_off(void) {
    ledc_set_duty(LEDC_MODE, BUZZER_LEDC_CHANNEL, 0);
    ledc_update_duty(LEDC_MODE, BUZZER_LEDC_CHANNEL);
}

static uint32_t angle_to_us(float servo_angle) {
    return SERVO_MIN_US + (uint32_t)((servo_angle / SERVO_MAX_DEGREES) * (SERVO_MAX_US - SERVO_MIN_US));
}

static void servo_set_us(uint32_t us) {
    if (us > SERVO_MAX_US) us = SERVO_MAX_US;
    if (us < SERVO_MIN_US) us = SERVO_MIN_US;

    uint32_t duty = (uint32_t)(((uint64_t)us * SERVO_MAX_DUTY) / SERVO_PERIOD_US);
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_MODE, LEDC_CHANNEL));
}

static void beep_limit_reached(void) {
    tone_on();
    vTaskDelay(pdMS_TO_TICKS(40));
    tone_off();
}

static void handle_encoder(void) {
    int count = 0;
    ESP_ERROR_CHECK(pcnt_unit_get_count(pcnt_unit, &count));

    int current_detent = count / PULSES_PER_DETENT;
    int delta_detents = current_detent - last_detent_count;
    last_detent_count = current_detent;

    if (delta_detents == 0) return;

    float step = low_mode ? STEP_DEGREES_LOW : STEP_DEGREES;
    float requested_angle = current_servo_angle + (delta_detents * step);

    if (requested_angle > SERVO_MAX_DEGREES) {
        current_servo_angle = SERVO_MAX_DEGREES;
        beep_limit_reached();
    } else if (requested_angle < 0.0f) {
        current_servo_angle = 0.0f;
        beep_limit_reached();
    } else {
        current_servo_angle = requested_angle;
    }

    uint32_t us = angle_to_us(current_servo_angle);
    servo_set_us(us);
    ESP_LOGI("SERVO", "angle: %.1f deg (крок: %.1f, low mode: %d)", current_servo_angle, step, low_mode);
}

static void handle_button(void) {
    int sw = gpio_get_level(ENCODER_GPIO_SW);
    bool pressed = (sw == 0);
    int64_t now = esp_timer_get_time() / 1000;

    if (pressed && prev_sw_state) {
        press_start_time = now;
        long_press_handled = false;
    }

    if (pressed && !long_press_handled && (now - press_start_time >= LONG_PRESS_MS)) {
        current_servo_angle = 90.0f;
        servo_set_us(angle_to_us(current_servo_angle));
        ESP_LOGI(TAG, "Servo angle - 90");
        long_press_handled = true;
    }

    if (!pressed && !prev_sw_state && !long_press_handled) {
        low_mode = !low_mode;
        ESP_LOGI(TAG, "Кнопка: low_mode = %d (крок тепер %.1f)", low_mode, low_mode ? STEP_DEGREES_LOW : STEP_DEGREES);
    }

    prev_sw_state = !pressed;
}

extern "C" void app_main(void) {
    encoder_init();
    servo_init();
    buzzer_init();
    servo_set_us(angle_to_us(current_servo_angle));

    while (1) {
        handle_encoder();
        handle_button();
        vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_PERIOD_MS));
    }
}