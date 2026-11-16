// SPDX-License-Identifier: GPL-2.0-only
/*
 * Fan speed and temperatures from the embedded controller of the Lenovo
 * IdeaPad 5 2-in-1 14Q8X9 (83GH), exposed through hwmon.
 *
 * The controller sits at 0x76 on the I2C bus the device tree calls i2c5. Its
 * register map is read from the firmware's ACPI tables (docs/thermals.md):
 *
 *   0x0c  8 bytes, one temperature per byte, in degrees Celsius. The firmware's
 *         thermal zones TZ39 to TZ43 read bytes 0 to 4.
 *   0xb9  2 bytes, little-endian: fan 1 speed in RPM.
 *
 * Each read is one I2C transfer: the register number is written, then the
 * value is read with a repeated start. That is what the ACPI tables describe,
 * and what was measured under Linux with i2ctransfer.
 *
 * The driver only reads. It never writes a register, and it never touches
 * 0x00, the event queue, where a read dequeues an event.
 */

#include <linux/err.h>
#include <linux/hwmon.h>
#include <linux/i2c.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>

#define EC_REG_TEMPS		0x0c
#define EC_TEMPS_LEN		8
#define EC_REG_FAN1		0xb9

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

static int ideapad_ec_probe(struct i2c_client *client)
{
	struct device *hwmon;
	int ret;

	if (!i2c_check_functionality(client->adapter,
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
	return PTR_ERR_OR_ZERO(hwmon);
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

MODULE_DESCRIPTION("Lenovo IdeaPad 5 2-in-1 (83GH) embedded controller fan and temperatures");
MODULE_LICENSE("GPL");
