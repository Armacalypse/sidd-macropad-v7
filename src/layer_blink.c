/*
 * Layer blink: flash the nice!nano's onboard LED N times to show the active layer.
 * Layer 1 (Reading) = 1 blink, layer 2 (Media) = 2 blinks, layer 3 (MITCAD) = 3 blinks.
 * Also blinks once at power-up. The LED stays off the rest of the time.
 *
 * v2: instead of listening for ZMK layer events (which never triggered a blink),
 * this checks the active layer every 300 ms and blinks when it changes.
 *
 * UNTESTED. Drives GPIO port 0 directly, so no devicetree changes are needed.
 * Written for ZMK v0.3 (Zephyr 3.5), where SYS_INIT functions take a device
 * argument. On newer ZMK/Zephyr (4.x) change layer_blink_init to take (void).
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

#include <zmk/keymap.h>

#define LED_PIN CONFIG_LAYER_BLINK_PIN
#define ON_MS CONFIG_LAYER_BLINK_ON_MS
#define OFF_MS CONFIG_LAYER_BLINK_OFF_MS
#define POLL_MS 300

#ifdef CONFIG_LAYER_BLINK_ACTIVE_LOW
#define LED_ACTIVE_LEVEL 0
#else
#define LED_ACTIVE_LEVEL 1
#endif

static const struct device *gpio_dev = DEVICE_DT_GET(DT_NODELABEL(gpio0));

static struct k_work_delayable poll_work;  /* checks which layer is active */
static struct k_work_delayable blink_work; /* toggles the LED */
static int blinks_left;
static bool led_is_on;
static int last_group = -1;

static void led_set(bool on) {
    gpio_pin_set_raw(gpio_dev, LED_PIN, on ? LED_ACTIVE_LEVEL : !LED_ACTIVE_LEVEL);
    led_is_on = on;
}

static void blink_handler(struct k_work *work) {
    if (!led_is_on) {
        led_set(true);
        k_work_reschedule(&blink_work, K_MSEC(ON_MS));
        return;
    }

    led_set(false);
    blinks_left--;
    if (blinks_left > 0) {
        k_work_reschedule(&blink_work, K_MSEC(OFF_MS));
    }
}

static void start_blinks(int count) {
    k_work_cancel_delayable(&blink_work);
    led_set(false);
    blinks_left = count;
    k_work_reschedule(&blink_work, K_NO_WAIT);
}

static void poll_handler(struct k_work *work) {
    int layer = zmk_keymap_highest_layer_active();
    /* Layer indexes 0 and 1 blink 1 and 2 times. Indexes 2 and 3 are the two
     * MITCAD sub-layers (X axis / Y axis) and both blink 3 times, so switching
     * between them does not blink. */
    int group = (layer >= 2) ? 3 : layer + 1;

    if (group != last_group) {
        last_group = group;
        start_blinks(group);
    }

    k_work_reschedule(&poll_work, K_MSEC(POLL_MS));
}

static int layer_blink_init(const struct device *dev) {
    ARG_UNUSED(dev);
    if (!device_is_ready(gpio_dev)) {
        return -ENODEV;
    }

    gpio_pin_configure(gpio_dev, LED_PIN, GPIO_OUTPUT);
    led_set(false);

    k_work_init_delayable(&poll_work, poll_handler);
    k_work_init_delayable(&blink_work, blink_handler);

    /* The first check, one second after power-up, gives the power-up blink. */
    k_work_reschedule(&poll_work, K_SECONDS(1));
    return 0;
}

SYS_INIT(layer_blink_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
