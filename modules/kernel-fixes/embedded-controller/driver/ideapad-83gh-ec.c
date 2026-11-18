// SPDX-License-Identifier: GPL-2.0-only
/*
 * Fan speed and temperatures from the embedded controller of the Lenovo
 * IdeaPad 5 2-in-1 14Q8X9 (83GH), exposed through hwmon, and its keyboard
 * backlight, exposed as an LED class device.
 *
 * The controller sits at 0x76 on the I2C bus the device tree calls i2c5. Its
 * register map is read from the firmware's ACPI tables (docs/thermals.md,
 * docs/keyboard-backlight.md):
 *
 *   0x0c  8 bytes, one temperature per byte, in degrees Celsius. The firmware's
 *         thermal zones TZ39 to TZ43 read bytes 0 to 4.
 *   0xb9  2 bytes, little-endian: fan 1 speed in RPM.
 *   0x08  1 byte, the keyboard backlight. The low nibble is the kind of
 *         backlight (3 on this machine: off, low, high and auto), the high
 *         nibble the state: 0 off, 1 low, 2 high, 3 auto.
 *
 * A read is one I2C transfer: the register number is written, then the value
 * is read with a repeated start. That is what the ACPI tables describe, and
 * what was measured under Linux with i2ctransfer. A write is the register
 * number followed by the value.
 *
 * The only register the driver writes is 0x08. Each of its four states was
 * written under Linux and switched the light as expected (measured). The
 * driver never touches 0x00, the event queue, where a read dequeues an event.
 */

#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/i2c.h>
#include <linux/leds.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>

#define EC_REG_TEMPS		0x0c
#define EC_TEMPS_LEN		8
#define EC_REG_FAN1		0xb9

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
static int ideapad_ec_kbd_probe(struct i2c_client *client)
{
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

	return devm_led_classdev_register(&client->dev, &kbd->led);
}

static int ideapad_ec_probe(struct i2c_client *client)
{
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

	hwmon = devm_hwmon_device_register_with_info(&client->dev,
						     "ideapad_83gh_ec", client,
						     &ideapad_ec_chip_info, NULL);
	if (IS_ERR(hwmon))
		return PTR_ERR(hwmon);

	return ideapad_ec_kbd_probe(client);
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
	},
	.probe = ideapad_ec_probe,
	.id_table = ideapad_ec_id,
};
module_i2c_driver(ideapad_ec_driver);

MODULE_DESCRIPTION("Lenovo IdeaPad 5 2-in-1 (83GH) embedded controller: fan, temperatures, keyboard backlight");
MODULE_LICENSE("GPL");
