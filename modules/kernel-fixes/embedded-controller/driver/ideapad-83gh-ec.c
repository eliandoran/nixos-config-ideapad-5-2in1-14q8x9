// SPDX-License-Identifier: GPL-2.0-only
/*
 * Fan speed and temperatures from the embedded controller of the Lenovo
 * IdeaPad 5 2-in-1 14Q8X9 (83GH), exposed through hwmon, and its keyboard
 * backlight, exposed as an LED class device. The driver also puts the
 * controller in its host mode, without which the Fn layer of the keyboard is
 * dead, and reports the keys that the controller sends as events.
 *
 * The controller sits at 0x76 on the I2C bus the device tree calls i2c5. Its
 * register map is read from the firmware's ACPI tables (docs/thermals.md,
 * docs/keyboard-backlight.md) and from the controller's firmware
 * (docs/fn-keys.md):
 *
 *   0x0c  8 bytes, one temperature per byte, in degrees Celsius. The firmware's
 *         thermal zones TZ39 to TZ43 read bytes 0 to 4.
 *   0xb9  2 bytes, little-endian: fan 1 speed in RPM.
 *   0x08  1 byte, the keyboard backlight. The low nibble is the kind of
 *         backlight (3 on this machine: off, low, high and auto), the high
 *         nibble the state: 0 off, 1 low, 2 high, 3 auto.
 *   0x01  1 byte of flags from the host. Bit 0 is the host mode: only while it
 *         is set does the controller run its Fn layer (Fn lock, Fn+Space, the
 *         shortcut keys on F7 and F9 to F11). The BIOS sets it before it
 *         starts a boot entry whose name looks like Windows', and for no
 *         other, so under Linux it is clear (docs/fn-keys.md). Bits 1 and 2
 *         are standby flags, which this driver leaves as they are.
 *   0x07  1 byte, the fan mode, which the controller obeys only in its host
 *         mode: 0x11 quiet, 0x14 balanced, 0x15 performance. Out of host mode
 *         it always runs the performance curve (docs/thermals.md).
 *
 * A read is one I2C transfer: the register number is written, then the value
 * is read with a repeated start. That is what the ACPI tables describe, and
 * what was measured under Linux with i2ctransfer. A write is the register
 * number followed by the value.
 *
 * The driver writes three registers. 0x08: each of its four states was written
 * under Linux and switched the light as expected (measured). 0x01: it sets the
 * host mode when it binds and after a resume, and clears it when it unbinds
 * and at shutdown; setting it by hand brought Fn+Space and Fn lock back
 * (measured). 0x07: with the host mode it selects the performance mode, so
 * that the fan keeps the curve it had without the host mode; Linux does not
 * throttle the CPUs by case temperature as Windows does, and what the other
 * curves do under Linux has not been measured.
 *
 *   0x00  1 byte, the pending event; reading it takes the event off the
 *         controller's queue. 0x04 is a key event.
 *   0x04  1 byte, the sub-event of the latest key event.
 *
 * In host mode the controller queues events and announces each with a short
 * low pulse on its interrupt line, TLMM GPIO 66 (docs/charging.md). If the
 * device tree gives the interrupt, the driver reads the events and reports the
 * three keys that exist only as events (microphone mute, airplane mode, the
 * star key) through an input device, and passes Fn+Space changes of the
 * backlight on to the LED class. Without the interrupt it never reads 0x00,
 * and the controller drops what nothing reads.
 */

#include <linux/bitmap.h>
#include <linux/bits.h>
#include <linux/cleanup.h>
#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/leds.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pm.h>

#define EC_REG_TEMPS		0x0c
#define EC_TEMPS_LEN		8
#define EC_REG_FAN1		0xb9

#define EC_REG_HOST		0x01
#define EC_HOST_MODE		BIT(0)
#define EC_REG_FAN_MODE		0x07
#define EC_FAN_MODE_PERFORMANCE	0x15

#define EC_REG_EVENT		0x00
#define EC_EVENT_KEY		0x04
#define EC_REG_SUBEVENT		0x04
#define EC_SUBEVENT_KBD_LIGHT	0x86
/* The controller's queue holds 16; twice that ends a drain that never empties. */
#define EC_EVENTS_MAX		32

#define EC_REG_KBD_LIGHT	0x08
#define EC_KBD_KIND_MASK	0x0f
#define EC_KBD_LEVEL_SHIFT	4
#define EC_KBD_LEVEL_HIGH	2
#define EC_KBD_LEVEL_AUTO	3
/* The firmware's "off, two levels and auto", the kind this machine has. */
#define EC_KBD_KIND_AUTO	3

/*
 * The bytes of the temperature block that the firmware uses, labelled with the
 * ACPI thermal zone that reads each one. What each sensor measures is not
 * known; the zone's throttling target is the best hint (docs/thermals.md).
 */
static const struct {
	u8 offset;
	const char *label;
} ideapad_ec_temps[] = {
	{ 0, "tz39" },	/* throttles all CPUs and the GPU */
	{ 1, "tz40" },	/* Wi-Fi */
	{ 2, "tz41" },	/* device PMBM */
	{ 3, "tz42" },	/* GPU */
	{ 4, "tz43" },	/* GPU */
};

static int ideapad_ec_read(struct device *dev, enum hwmon_sensor_types type,
		   u32 attr, int channel, long *val)
{
	struct i2c_client *client = dev_get_drvdata(dev);
	u8 buf[EC_TEMPS_LEN];
	int ret;

	switch (type) {
	case hwmon_fan:
		ret = i2c_smbus_read_word_data(client, EC_REG_FAN1);
		if (ret < 0)
			return ret;
		*val = ret;
		return 0;
	case hwmon_temp:
		ret = i2c_smbus_read_i2c_block_data(client, EC_REG_TEMPS,
						    EC_TEMPS_LEN, buf);
		if (ret < 0)
			return ret;
		if (ret != EC_TEMPS_LEN)
			return -EIO;
		*val = buf[ideapad_ec_temps[channel].offset] * 1000L;
		return 0;
	default:
		return -EOPNOTSUPP;
	}
}

static int ideapad_ec_read_string(struct device *dev, enum hwmon_sensor_types type,
			  u32 attr, int channel, const char **str)
{
	if (type != hwmon_temp || attr != hwmon_temp_label)
		return -EOPNOTSUPP;
	*str = ideapad_ec_temps[channel].label;
	return 0;
}

static umode_t ideapad_ec_is_visible(const void *data, enum hwmon_sensor_types type,
			     u32 attr, int channel)
{
	return 0444;
}

static const struct hwmon_channel_info * const ideapad_ec_info[] = {
	HWMON_CHANNEL_INFO(fan, HWMON_F_INPUT),
	HWMON_CHANNEL_INFO(temp,
			   HWMON_T_INPUT | HWMON_T_LABEL,
			   HWMON_T_INPUT | HWMON_T_LABEL,
			   HWMON_T_INPUT | HWMON_T_LABEL,
			   HWMON_T_INPUT | HWMON_T_LABEL,
			   HWMON_T_INPUT | HWMON_T_LABEL),
	NULL
};

static const struct hwmon_ops ideapad_ec_hwmon_ops = {
	.is_visible = ideapad_ec_is_visible,
	.read = ideapad_ec_read,
	.read_string = ideapad_ec_read_string,
};

static const struct hwmon_chip_info ideapad_ec_chip_info = {
	.ops = &ideapad_ec_hwmon_ops,
	.info = ideapad_ec_info,
};

struct ideapad_ec_kbd {
	struct led_classdev led;
	struct i2c_client *client;
};

struct ideapad_ec {
	struct i2c_client *client;
	struct ideapad_ec_kbd *kbd;	/* NULL if the backlight is not registered */
	struct input_dev *input;	/* NULL without an interrupt */
	struct mutex events_lock;	/* one reader of the event queue at a time */
};

#define to_kbd(cdev) container_of(cdev, struct ideapad_ec_kbd, led)

static int ideapad_ec_kbd_write(struct ideapad_ec_kbd *kbd, u8 level)
{
	return i2c_smbus_write_byte_data(kbd->client, EC_REG_KBD_LIGHT,
					 level << EC_KBD_LEVEL_SHIFT |
					 EC_KBD_KIND_AUTO);
}

static int ideapad_ec_kbd_level(struct ideapad_ec_kbd *kbd)
{
	int ret = i2c_smbus_read_byte_data(kbd->client, EC_REG_KBD_LIGHT);

	return ret < 0 ? ret : ret >> EC_KBD_LEVEL_SHIFT;
}

static int ideapad_ec_kbd_set(struct led_classdev *led,
			      enum led_brightness brightness)
{
	return ideapad_ec_kbd_write(to_kbd(led), brightness);
}

/* Auto has no brightness of its own; it reads as off. */
static enum led_brightness ideapad_ec_kbd_get(struct led_classdev *led)
{
	int level = ideapad_ec_kbd_level(to_kbd(led));

	return level < 0 || level > EC_KBD_LEVEL_HIGH ? LED_OFF : level;
}

/*
 * auto reads 1 while the controller chooses the level by itself. Writing 1
 * selects auto; writing 0 leaves it for the last brightness set through the
 * LED class.
 */
static ssize_t kbd_auto_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	struct led_classdev *led = dev_get_drvdata(dev);
	int level = ideapad_ec_kbd_level(to_kbd(led));

	if (level < 0)
		return level;
	return sysfs_emit(buf, "%d\n", level == EC_KBD_LEVEL_AUTO);
}

static ssize_t kbd_auto_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct led_classdev *led = dev_get_drvdata(dev);
	bool on;
	int ret;

	ret = kstrtobool(buf, &on);
	if (ret)
		return ret;
	ret = ideapad_ec_kbd_write(to_kbd(led),
				   on ? EC_KBD_LEVEL_AUTO : led->brightness);
	return ret ? ret : count;
}
/* Not DEVICE_ATTR_RW(auto): the kernel defines auto as a macro. */
static struct device_attribute dev_attr_kbd_auto = {
	.attr = { .name = "auto", .mode = 0644 },
	.show = kbd_auto_show,
	.store = kbd_auto_store,
};

static struct attribute *ideapad_ec_kbd_attrs[] = {
	&dev_attr_kbd_auto.attr,
	NULL
};
ATTRIBUTE_GROUPS(ideapad_ec_kbd);

/*
 * Registered only when the register holds the kind of backlight this machine
 * was measured with, so that a controller with another layout is never
 * written.
 */
static int ideapad_ec_kbd_probe(struct ideapad_ec *ec)
{
	struct i2c_client *client = ec->client;
	struct ideapad_ec_kbd *kbd;
	int ret;

	ret = i2c_smbus_read_byte_data(client, EC_REG_KBD_LIGHT);
	if (ret < 0)
		return ret;
	if ((ret & EC_KBD_KIND_MASK) != EC_KBD_KIND_AUTO) {
		dev_info(&client->dev,
			 "unknown keyboard backlight register value %#x, not registered\n",
			 ret);
		return 0;
	}

	kbd = devm_kzalloc(&client->dev, sizeof(*kbd), GFP_KERNEL);
	if (!kbd)
		return -ENOMEM;
	kbd->client = client;
	kbd->led.name = "ideapad::kbd_backlight";
	kbd->led.max_brightness = EC_KBD_LEVEL_HIGH;
	kbd->led.brightness_set_blocking = ideapad_ec_kbd_set;
	kbd->led.brightness_get = ideapad_ec_kbd_get;
	kbd->led.groups = ideapad_ec_kbd_groups;
	if (IS_ENABLED(CONFIG_LEDS_BRIGHTNESS_HW_CHANGED))
		kbd->led.flags |= LED_BRIGHT_HW_CHANGED;

	ret = devm_led_classdev_register(&client->dev, &kbd->led);
	if (ret)
		return ret;
	ec->kbd = kbd;
	return 0;
}

/*
 * Sets or clears the host mode and leaves the other bits of the register, the
 * standby flags, as they are.
 */
static int ideapad_ec_host_mode(struct i2c_client *client, bool on)
{
	int ret = i2c_smbus_read_byte_data(client, EC_REG_HOST);

	if (ret < 0)
		return ret;
	ret = on ? ret | EC_HOST_MODE : ret & ~EC_HOST_MODE;
	return i2c_smbus_write_byte_data(client, EC_REG_HOST, ret);
}

/*
 * The controller takes up the host mode a while after the bit is set, not at
 * once. The fan mode is written right away all the same: the controller keeps
 * a valid mode that is already there (measured).
 */
static int ideapad_ec_host_enter(struct i2c_client *client)
{
	int ret = ideapad_ec_host_mode(client, true);

	if (ret)
		return ret;
	return i2c_smbus_write_byte_data(client, EC_REG_FAN_MODE,
					 EC_FAN_MODE_PERFORMANCE);
}

static void ideapad_ec_host_leave(struct i2c_client *client)
{
	int ret = ideapad_ec_host_mode(client, false);

	if (ret)
		dev_warn(&client->dev, "leaving the host mode failed: %d\n", ret);
}

/*
 * The keys that reach the host only as events of the controller, with the key
 * codes mainline's ideapad-laptop gives the same events on x86. Each was
 * pressed under Linux and produced its sub-event (measured).
 */
static const struct {
	u8 subevent;
	unsigned int key;
} ideapad_ec_keys[] = {
	{ 0x70, KEY_FAVORITES },	/* the star key */
	{ 0x84, KEY_MICMUTE },
	{ 0x85, KEY_RFKILL },		/* airplane mode */
};

static void ideapad_ec_subevent(struct ideapad_ec *ec, u8 subevent)
{
	unsigned int i;

	/*
	 * Fn+Space: the controller has already changed the light. Tell the LED
	 * class, which passes it on where the kernel has
	 * CONFIG_LEDS_BRIGHTNESS_HW_CHANGED.
	 */
	if (subevent == EC_SUBEVENT_KBD_LIGHT) {
		if (ec->kbd)
			led_classdev_notify_brightness_hw_changed(&ec->kbd->led,
				ideapad_ec_kbd_get(&ec->kbd->led));
		return;
	}

	for (i = 0; i < ARRAY_SIZE(ideapad_ec_keys); i++) {
		if (ideapad_ec_keys[i].subevent != subevent)
			continue;
		input_report_key(ec->input, ideapad_ec_keys[i].key, 1);
		input_sync(ec->input);
		input_report_key(ec->input, ideapad_ec_keys[i].key, 0);
		input_sync(ec->input);
		return;
	}

	/* Fn lock on and off (0x71, 0x72) end here: the controller keeps it. */
	dev_dbg(&ec->client->dev, "key event %#x ignored\n", subevent);
}

/*
 * Reads events until the queue is empty. A read of the event register takes
 * one event off the queue. For a key event the sub-event register says which;
 * it holds only the latest one, not one per queued event (measured: six queued
 * key events all read the last sub-event). So a sub-event is acted on once per
 * pass, however many queued events show it.
 *
 * With report false the events are taken off and dropped: for what was queued
 * before the driver bound or while the system slept.
 */
static void ideapad_ec_drain(struct ideapad_ec *ec, bool report)
{
	struct i2c_client *client = ec->client;
	DECLARE_BITMAP(seen, 256) = { };
	unsigned int i;
	int event, subevent;

	guard(mutex)(&ec->events_lock);

	for (i = 0; i < EC_EVENTS_MAX; i++) {
		event = i2c_smbus_read_byte_data(client, EC_REG_EVENT);
		if (event <= 0)
			return;
		if (event != EC_EVENT_KEY) {
			/* 0x0a host mode on, 0x9e and 0x9f charging, others. */
			dev_dbg(&client->dev, "event %#x ignored\n", event);
			continue;
		}
		subevent = i2c_smbus_read_byte_data(client, EC_REG_SUBEVENT);
		if (subevent < 0)
			return;
		if (report && !test_and_set_bit(subevent, seen))
			ideapad_ec_subevent(ec, subevent);
	}
}

static irqreturn_t ideapad_ec_irq(int irq, void *data)
{
	ideapad_ec_drain(data, true);
	return IRQ_HANDLED;
}

/*
 * The event keys, and the interrupt that announces them. The controller pulls
 * the line low for a moment for each event and repeats that a few times while
 * the event is unread (measured: eight pulses 209 ms apart), so the interrupt
 * is edge-triggered.
 */
static int ideapad_ec_events_probe(struct ideapad_ec *ec)
{
	struct i2c_client *client = ec->client;
	struct input_dev *input;
	unsigned int i;
	int ret;

	input = devm_input_allocate_device(&client->dev);
	if (!input)
		return -ENOMEM;
	input->name = "IdeaPad 5 2-in-1 extra keys";
	input->phys = "ideapad-83gh-ec/input0";
	input->id.bustype = BUS_I2C;
	for (i = 0; i < ARRAY_SIZE(ideapad_ec_keys); i++)
		input_set_capability(input, EV_KEY, ideapad_ec_keys[i].key);
	ret = input_register_device(input);
	if (ret)
		return ret;
	ec->input = input;

	return devm_request_threaded_irq(&client->dev, client->irq, NULL,
					 ideapad_ec_irq, IRQF_ONESHOT,
					 "ideapad-83gh-ec", ec);
}

static int ideapad_ec_resume(struct device *dev)
{
	struct ideapad_ec *ec = dev_get_drvdata(dev);
	int ret = ideapad_ec_host_enter(ec->client);

	if (ec->input)
		ideapad_ec_drain(ec, false);
	return ret;
}

static DEFINE_SIMPLE_DEV_PM_OPS(ideapad_ec_pm_ops, NULL, ideapad_ec_resume);

static int ideapad_ec_probe(struct i2c_client *client)
{
	struct ideapad_ec *ec;
	struct device *hwmon;
	int ret;

	if (!i2c_check_functionality(client->adapter,
				     I2C_FUNC_SMBUS_READ_BYTE_DATA |
				     I2C_FUNC_SMBUS_WRITE_BYTE_DATA |
				     I2C_FUNC_SMBUS_READ_WORD_DATA |
				     I2C_FUNC_SMBUS_READ_I2C_BLOCK))
		return -ENODEV;

	/* One read to make sure the controller answers at this address. */
	ret = i2c_smbus_read_word_data(client, EC_REG_FAN1);
	if (ret < 0)
		return dev_err_probe(&client->dev, ret,
				     "embedded controller does not answer\n");

	ec = devm_kzalloc(&client->dev, sizeof(*ec), GFP_KERNEL);
	if (!ec)
		return -ENOMEM;
	ec->client = client;
	ret = devm_mutex_init(&client->dev, &ec->events_lock);
	if (ret)
		return ret;
	i2c_set_clientdata(client, ec);

	hwmon = devm_hwmon_device_register_with_info(&client->dev,
						     "ideapad_83gh_ec", client,
						     &ideapad_ec_chip_info, NULL);
	if (IS_ERR(hwmon))
		return PTR_ERR(hwmon);

	ret = ideapad_ec_kbd_probe(ec);
	if (ret)
		return ret;

	/*
	 * Without an interrupt in the device tree the event queue is left
	 * alone, as it is out of host mode: the controller drops what nothing
	 * reads.
	 */
	if (client->irq > 0) {
		ret = ideapad_ec_events_probe(ec);
		if (ret)
			return ret;
	}

	/* Last, so that a failed probe does not leave the mode on. */
	ret = ideapad_ec_host_enter(client);
	if (ret)
		dev_warn(&client->dev, "entering the host mode failed: %d\n", ret);
	if (ec->input)
		ideapad_ec_drain(ec, false);
	return 0;
}

static const struct of_device_id ideapad_ec_of_match[] = {
	{ .compatible = "lenovo,ideapad-5-2in1-ec" },
	{ }
};
MODULE_DEVICE_TABLE(of, ideapad_ec_of_match);

static const struct i2c_device_id ideapad_ec_id[] = {
	{ "ideapad-83gh-ec" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, ideapad_ec_id);

static struct i2c_driver ideapad_ec_driver = {
	.driver = {
		.name = "ideapad-83gh-ec",
		.of_match_table = ideapad_ec_of_match,
		.pm = pm_sleep_ptr(&ideapad_ec_pm_ops),
	},
	.probe = ideapad_ec_probe,
	.remove = ideapad_ec_host_leave,
	.shutdown = ideapad_ec_host_leave,
	.id_table = ideapad_ec_id,
};
module_i2c_driver(ideapad_ec_driver);

MODULE_DESCRIPTION("Lenovo IdeaPad 5 2-in-1 (83GH) embedded controller: fan, temperatures, keyboard backlight, host mode, event keys");
MODULE_LICENSE("GPL");
