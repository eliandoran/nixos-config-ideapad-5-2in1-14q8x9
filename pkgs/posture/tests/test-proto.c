#include <string.h>

#include "proto.h"

static void
assert_bytes (GByteArray *b, const guint8 *expected, gsize len)
{
	g_assert_cmpmem (b->data, b->len, expected, len);
	g_byte_array_unref (b);
}

/* The payload that started the hinge sensor on the 83GH: 08 00 08 01. */
static void
test_hinge_config (void)
{
	const gint32 bodies[] = { 0, 1 };
	const guint8 expected[] = { 0x08, 0x00, 0x08, 0x01 };

	assert_bytes (ssc_encode_hinge_config (bodies, 2), expected, sizeof expected);
}

static void
test_hinge_config_negative (void)
{
	const gint32 bodies[] = { -1 };
	const guint8 expected[] = { 0x08, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01 };

	assert_bytes (ssc_encode_hinge_config (bodies, 1), expected, sizeof expected);
}

static void
test_suid_lookup (void)
{
	const guint8 expected[] = {
		0x0a, 0x0b, 'h', 'i', 'n', 'g', 'e', '_', 'a', 'n', 'g', 'l', 'e',
		0x10, 0x00, /* no updates */
		0x18, 0x01, /* default only */
	};

	assert_bytes (ssc_encode_suid_lookup ("hinge_angle"), expected, sizeof expected);
}

static void
test_request (void)
{
	const SscUid uid = { 0x0807060504030201ULL, 0x100f0e0d0c0b0a09ULL };
	const guint8 payload[] = { 0x08, 0x00, 0x08, 0x01 };
	const guint8 expected[] = {
		0x0a, 0x12, /* uid */
		0x09, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
		0x11, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10,
		0x15, 0x00, 0x02, 0x00, 0x00, /* msg_id 512 */
		0x1a, 0x04, 0x08, 0x01, 0x10, 0x01, /* APSS, no wake-up */
		0x22, 0x06, 0x12, 0x04, 0x08, 0x00, 0x08, 0x01, /* body with payload */
	};

	assert_bytes (ssc_encode_request (uid, 512, SSC_DELIVERY_NO_WAKEUP, payload, sizeof payload),
		      expected, sizeof expected);
}

static void
test_request_without_payload (void)
{
	const SscUid uid = { 1, 2 };
	GByteArray *b = ssc_encode_request (uid, SSC_MSG_DISABLE, SSC_DELIVERY_WAKEUP, NULL, 0);

	/* ...msg_id 10, wake-up, and an empty body */
	const guint8 tail[] = { 0x15, 0x0a, 0x00, 0x00, 0x00, 0x1a, 0x04, 0x08, 0x01, 0x10, 0x00, 0x22, 0x00 };
	g_assert_cmpuint (b->len, ==, 20 + sizeof tail);
	g_assert_cmpmem (b->data + 20, sizeof tail, tail, sizeof tail);
	g_byte_array_unref (b);
}

/* Two readings as the 83GH's sensor core sends them, padding included. */
static void
test_sensor_event (void)
{
	const guint8 reading[] = { 0x0a, 0x08, 0xc3, 0x2f, 0xd9, 0x42, 0x00, 0x00, 0x80, 0x3f, 0x10, 0x03, 0, 0, 0, 0 };
	const guint8 unreliable[] = { 0x0a, 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0x10, 0x00, 0, 0, 0, 0 };
	gfloat v[2];
	gsize n;
	guint32 status;

	g_assert_true (ssc_decode_sensor_event (reading, sizeof reading, v, 2, &n, &status));
	g_assert_cmpuint (n, ==, 2);
	g_assert_cmpfloat_with_epsilon (v[0], 108.59f, 0.01f);
	g_assert_cmpfloat (v[1], ==, 1.0f);
	g_assert_cmpuint (status, ==, 3);

	g_assert_true (ssc_decode_sensor_event (unreliable, sizeof unreliable, v, 2, &n, &status));
	g_assert_cmpuint (n, ==, 2);
	g_assert_cmpuint (status, ==, 0);
}

static void
test_sensor_event_unpacked (void)
{
	const guint8 buf[] = { 0x0d, 0x00, 0x00, 0x34, 0x43, 0x0d, 0x00, 0x00, 0x40, 0x40, 0x10, 0x02 };
	gfloat v[1];
	gsize n;
	guint32 status;

	/* more values than room: the rest are counted out */
	g_assert_true (ssc_decode_sensor_event (buf, sizeof buf, v, 1, &n, &status));
	g_assert_cmpuint (n, ==, 1);
	g_assert_cmpfloat (v[0], ==, 180.0f);
	g_assert_cmpuint (status, ==, 2);
}

static void
test_sensor_event_malformed (void)
{
	const guint8 odd_packed[] = { 0x0a, 0x03, 0x00, 0x00, 0x00 };
	const guint8 too_long[] = { 0x0a, 0x08, 0x00, 0x00 };
	const guint8 bad_varint[] = { 0x10, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01 };
	const guint8 bad_wire[] = { 0x0b };
	const guint8 zero_then_data[] = { 0x10, 0x03, 0x00, 0x10, 0x03 };
	gfloat v[2];
	gsize n;
	guint32 status;

	g_assert_false (ssc_decode_sensor_event (zero_then_data, sizeof zero_then_data, v, 2, &n, &status));
	g_assert_false (ssc_decode_sensor_event (odd_packed, sizeof odd_packed, v, 2, &n, &status));
	g_assert_false (ssc_decode_sensor_event (too_long, sizeof too_long, v, 2, &n, &status));
	g_assert_false (ssc_decode_sensor_event (bad_varint, sizeof bad_varint, v, 2, &n, &status));
	g_assert_false (ssc_decode_sensor_event (bad_wire, sizeof bad_wire, v, 2, &n, &status));
}

typedef struct {
	guint count;
	SscUid uid;
	SscEvent events[4];
} Collected;

static void
collect (SscUid uid, const SscEvent *ev, gpointer user_data)
{
	Collected *c = user_data;

	c->uid = uid;
	if (c->count < G_N_ELEMENTS (c->events))
		c->events[c->count] = *ev;
	c->count++;
}

static void
test_response (void)
{
	const guint8 buf[] = {
		0x0a, 0x12,
		0x09, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab,
		0x11, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab, 0xab,
		0x12, 0x12, /* event 1 */
		0x0d, 0x00, 0x03, 0x00, 0x00, /* msg_id 768 */
		0x11, 0x2a, 0, 0, 0, 0, 0, 0, 0, /* timestamp 42 */
		0x1a, 0x02, 0xaa, 0xbb, /* payload */
		0x12, 0x05, /* event 2, no payload */
		0x0d, 0x82, 0x00, 0x00, 0x00, /* msg_id 130 */
	};
	Collected c = { 0 };

	g_assert_true (ssc_decode_response (buf, sizeof buf, collect, &c));
	g_assert_cmpuint (c.count, ==, 2);
	g_assert_cmphex (c.uid.low, ==, SSC_SUID_LOOKUP_UID);
	g_assert_cmphex (c.uid.high, ==, SSC_SUID_LOOKUP_UID);
	g_assert_cmpuint (c.events[0].msg_id, ==, SSC_MSG_SUID_EVENT);
	g_assert_cmpuint (c.events[0].timestamp, ==, 42);
	g_assert_cmpuint (c.events[0].payload_len, ==, 2);
	g_assert_cmphex (c.events[0].payload[1], ==, 0xbb);
	g_assert_cmpuint (c.events[1].msg_id, ==, SSC_MSG_ERROR_EVENT);
	g_assert_cmpuint (c.events[1].payload_len, ==, 0);
}

static void
test_response_malformed (void)
{
	const guint8 no_uid[] = { 0x12, 0x05, 0x0d, 0x82, 0x00, 0x00, 0x00 };
	const guint8 truncated[] = { 0x0a, 0x12, 0x09, 0xab };
	const guint8 event_without_id[] = {
		0x0a, 0x12,
		0x09, 1, 0, 0, 0, 0, 0, 0, 0,
		0x11, 2, 0, 0, 0, 0, 0, 0, 0,
		0x12, 0x02, 0x1a, 0x00,
	};
	Collected c = { 0 };

	g_assert_false (ssc_decode_response (no_uid, sizeof no_uid, collect, &c));
	g_assert_false (ssc_decode_response (truncated, sizeof truncated, collect, &c));
	g_assert_false (ssc_decode_response (event_without_id, sizeof event_without_id, collect, &c));
	g_assert_cmpuint (c.count, ==, 0);
}

static void
test_suid_event (void)
{
	const guint8 buf[] = {
		0x0a, 0x0b, 'h', 'i', 'n', 'g', 'e', '_', 'a', 'n', 'g', 'l', 'e',
		0x12, 0x12,
		0x09, 0xa1, 0, 0, 0, 0, 0, 0, 0,
		0x11, 0xee, 0, 0, 0, 0, 0, 0, 0,
	};
	const guint8 none[] = { 0x0a, 0x0b, 'h', 'i', 'n', 'g', 'e', '_', 'a', 'n', 'g', 'l', 'e' };
	SscUid uid;

	g_assert_true (ssc_decode_suid_event (buf, sizeof buf, &uid));
	g_assert_cmphex (uid.low, ==, 0xa1);
	g_assert_cmphex (uid.high, ==, 0xee);
	g_assert_false (ssc_decode_suid_event (none, sizeof none, &uid));
}

static void
test_error_event (void)
{
	const guint8 buf[] = { 0x08, 0x02 };
	guint32 error;

	g_assert_true (ssc_decode_error_event (buf, sizeof buf, &error));
	g_assert_cmpuint (error, ==, 2);
}

int
main (int argc, char **argv)
{
	g_test_init (&argc, &argv, NULL);
	g_test_add_func ("/proto/hinge-config", test_hinge_config);
	g_test_add_func ("/proto/hinge-config-negative", test_hinge_config_negative);
	g_test_add_func ("/proto/suid-lookup", test_suid_lookup);
	g_test_add_func ("/proto/request", test_request);
	g_test_add_func ("/proto/request-without-payload", test_request_without_payload);
	g_test_add_func ("/proto/sensor-event", test_sensor_event);
	g_test_add_func ("/proto/sensor-event-unpacked", test_sensor_event_unpacked);
	g_test_add_func ("/proto/sensor-event-malformed", test_sensor_event_malformed);
	g_test_add_func ("/proto/response", test_response);
	g_test_add_func ("/proto/response-malformed", test_response_malformed);
	g_test_add_func ("/proto/suid-event", test_suid_event);
	g_test_add_func ("/proto/error-event", test_error_event);
	return g_test_run ();
}
