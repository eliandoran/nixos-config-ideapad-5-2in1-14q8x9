#include "proto.h"

#include <string.h>

enum {
	WIRE_VARINT = 0,
	WIRE_FIXED64 = 1,
	WIRE_LEN = 2,
	WIRE_FIXED32 = 5,
};

/* --- Writing --- */

static void
put_varint (GByteArray *b, guint64 v)
{
	do {
		guint8 byte = v & 0x7f;
		v >>= 7;
		if (v)
			byte |= 0x80;
		g_byte_array_append (b, &byte, 1);
	} while (v);
}

static void
put_tag (GByteArray *b, guint field, guint wire)
{
	put_varint (b, ((guint64) field << 3) | wire);
}

static void
put_fixed32 (GByteArray *b, guint field, guint32 v)
{
	guint32 le = GUINT32_TO_LE (v);
	put_tag (b, field, WIRE_FIXED32);
	g_byte_array_append (b, (guint8 *) &le, 4);
}

static void
put_fixed64 (GByteArray *b, guint field, guint64 v)
{
	guint64 le = GUINT64_TO_LE (v);
	put_tag (b, field, WIRE_FIXED64);
	g_byte_array_append (b, (guint8 *) &le, 8);
}

static void
put_bytes (GByteArray *b, guint field, const guint8 *data, gsize len)
{
	put_tag (b, field, WIRE_LEN);
	put_varint (b, len);
	if (len)
		g_byte_array_append (b, data, len);
}

static void
put_message (GByteArray *b, guint field, GByteArray *msg)
{
	put_bytes (b, field, msg->data, msg->len);
	g_byte_array_unref (msg);
}

GByteArray *
ssc_encode_request (SscUid uid, guint32 msg_id, guint32 delivery,
		    const guint8 *payload, gsize payload_len)
{
	GByteArray *b = g_byte_array_new ();
	GByteArray *u = g_byte_array_new ();
	GByteArray *config = g_byte_array_new ();
	GByteArray *body = g_byte_array_new ();

	put_fixed64 (u, 1, uid.low);
	put_fixed64 (u, 2, uid.high);

	put_tag (config, 1, WIRE_VARINT);
	put_varint (config, SSC_PROCESSOR_APSS);
	put_tag (config, 2, WIRE_VARINT);
	put_varint (config, delivery);

	if (payload_len)
		put_bytes (body, 2, payload, payload_len);

	put_message (b, 1, u);
	put_fixed32 (b, 2, msg_id);
	put_message (b, 3, config);
	put_message (b, 4, body);
	return b;
}

GByteArray *
ssc_encode_suid_lookup (const gchar *data_type)
{
	GByteArray *b = g_byte_array_new ();

	put_bytes (b, 1, (const guint8 *) data_type, strlen (data_type));
	put_tag (b, 2, WIRE_VARINT); /* no updates when sensors appear later */
	put_varint (b, 0);
	put_tag (b, 3, WIRE_VARINT); /* the default sensor of the type only */
	put_varint (b, 1);
	return b;
}

GByteArray *
ssc_encode_hinge_config (const gint32 *rigid_bodies, gsize n)
{
	GByteArray *b = g_byte_array_new ();

	/* proto2 without [packed]: one tag per element. Negative int32 values
	 * are sign-extended to ten bytes, as protobuf does. */
	for (gsize i = 0; i < n; i++) {
		put_tag (b, 1, WIRE_VARINT);
		put_varint (b, (guint64) (gint64) rigid_bodies[i]);
	}
	return b;
}

/* --- Reading --- */

typedef struct {
	const guint8 *p;
	const guint8 *end;
} Reader;

typedef struct {
	guint field;
	guint wire;
	guint64 value;          /* varint, fixed32, fixed64 */
	const guint8 *data;     /* length-delimited */
	gsize len;
} Field;

static gboolean
get_varint (Reader *r, guint64 *v)
{
	guint64 result = 0;

	for (guint shift = 0; shift < 64; shift += 7) {
		if (r->p >= r->end)
			return FALSE;
		guint8 byte = *r->p++;
		result |= (guint64) (byte & 0x7f) << shift;
		if (!(byte & 0x80)) {
			*v = result;
			return TRUE;
		}
	}
	return FALSE;
}

/* The next field, or FALSE at the end (*ok tells a clean end from an error). */
static gboolean
next_field (Reader *r, Field *f, gboolean *ok)
{
	guint64 key;

	*ok = TRUE;
	if (r->p == r->end)
		return FALSE;
	/* The sensor core pads its events with zero bytes (measured: a 12-byte
	 * reading arrives as 16 bytes). Zeros to the end are padding; a zero
	 * followed by anything else is an error. */
	if (*r->p == 0) {
		for (const guint8 *q = r->p; q < r->end; q++)
			if (*q) {
				*ok = FALSE;
				return FALSE;
			}
		r->p = r->end;
		return FALSE;
	}
	if (!get_varint (r, &key) || (key >> 3) == 0 || (key >> 3) > G_MAXUINT) {
		*ok = FALSE;
		return FALSE;
	}
	f->field = key >> 3;
	f->wire = key & 7;

	switch (f->wire) {
	case WIRE_VARINT:
		if (!get_varint (r, &f->value))
			break;
		return TRUE;
	case WIRE_FIXED64: {
		guint64 le;
		if (r->end - r->p < 8)
			break;
		memcpy (&le, r->p, 8);
		r->p += 8;
		f->value = GUINT64_FROM_LE (le);
		return TRUE;
	}
	case WIRE_FIXED32: {
		guint32 le;
		if (r->end - r->p < 4)
			break;
		memcpy (&le, r->p, 4);
		r->p += 4;
		f->value = GUINT32_FROM_LE (le);
		return TRUE;
	}
	case WIRE_LEN: {
		guint64 len;
		if (!get_varint (r, &len) || len > (guint64) (r->end - r->p))
			break;
		f->data = r->p;
		f->len = len;
		r->p += len;
		return TRUE;
	}
	default:
		break;
	}
	*ok = FALSE;
	return FALSE;
}

static gboolean
decode_uid (const guint8 *buf, gsize len, SscUid *uid)
{
	Reader r = { buf, buf + len };
	Field f;
	gboolean ok, have_low = FALSE, have_high = FALSE;

	while (next_field (&r, &f, &ok)) {
		if (f.wire != WIRE_FIXED64)
			continue;
		if (f.field == 1) {
			uid->low = f.value;
			have_low = TRUE;
		} else if (f.field == 2) {
			uid->high = f.value;
			have_high = TRUE;
		}
	}
	return ok && have_low && have_high;
}

static gboolean
decode_event (const guint8 *buf, gsize len, SscEvent *ev)
{
	Reader r = { buf, buf + len };
	Field f;
	gboolean ok, have_id = FALSE;

	memset (ev, 0, sizeof *ev);
	while (next_field (&r, &f, &ok)) {
		if (f.field == 1 && f.wire == WIRE_FIXED32) {
			ev->msg_id = f.value;
			have_id = TRUE;
		} else if (f.field == 2 && f.wire == WIRE_FIXED64) {
			ev->timestamp = f.value;
		} else if (f.field == 3 && f.wire == WIRE_LEN) {
			ev->payload = f.data;
			ev->payload_len = f.len;
		}
	}
	return ok && have_id;
}

gboolean
ssc_decode_response (const guint8 *buf, gsize len, SscEventFunc func, gpointer user_data)
{
	Reader r = { buf, buf + len };
	Field f;
	gboolean ok, have_uid = FALSE;
	SscUid uid = { 0, 0 };
	GArray *events = g_array_new (FALSE, FALSE, sizeof (SscEvent));

	/* The uid comes first on the wire, but nothing requires it to. */
	while (next_field (&r, &f, &ok)) {
		if (f.wire != WIRE_LEN)
			continue;
		if (f.field == 1) {
			if (!decode_uid (f.data, f.len, &uid)) {
				ok = FALSE;
				break;
			}
			have_uid = TRUE;
		} else if (f.field == 2) {
			SscEvent ev;
			if (!decode_event (f.data, f.len, &ev)) {
				ok = FALSE;
				break;
			}
			g_array_append_val (events, ev);
		}
	}

	ok = ok && have_uid;
	if (ok)
		for (guint i = 0; i < events->len; i++)
			func (uid, &g_array_index (events, SscEvent, i), user_data);
	g_array_unref (events);
	return ok;
}

gboolean
ssc_decode_suid_event (const guint8 *buf, gsize len, SscUid *uid)
{
	Reader r = { buf, buf + len };
	Field f;
	gboolean ok;

	while (next_field (&r, &f, &ok))
		if (f.field == 2 && f.wire == WIRE_LEN)
			return decode_uid (f.data, f.len, uid);
	return FALSE;
}

static gfloat
float_from_bits (guint32 bits)
{
	gfloat v;
	memcpy (&v, &bits, sizeof v);
	return v;
}

gboolean
ssc_decode_sensor_event (const guint8 *buf, gsize len, gfloat *values,
			 gsize max_values, gsize *n_values, guint32 *status)
{
	Reader r = { buf, buf + len };
	Field f;
	gboolean ok;

	*n_values = 0;
	*status = 0;
	while (next_field (&r, &f, &ok)) {
		if (f.field == 1 && f.wire == WIRE_LEN) {
			/* packed floats */
			if (f.len % 4)
				return FALSE;
			for (gsize i = 0; i < f.len / 4; i++) {
				guint32 le;
				memcpy (&le, f.data + 4 * i, 4);
				if (*n_values < max_values)
					values[*n_values] = float_from_bits (GUINT32_FROM_LE (le));
				(*n_values)++;
			}
		} else if (f.field == 1 && f.wire == WIRE_FIXED32) {
			/* unpacked floats */
			if (*n_values < max_values)
				values[*n_values] = float_from_bits ((guint32) f.value);
			(*n_values)++;
		} else if (f.field == 2 && f.wire == WIRE_VARINT) {
			*status = (guint32) f.value;
		}
	}
	if (*n_values > max_values)
		*n_values = max_values;
	return ok;
}

gboolean
ssc_decode_error_event (const guint8 *buf, gsize len, guint32 *error)
{
	Reader r = { buf, buf + len };
	Field f;
	gboolean ok;

	*error = 0;
	while (next_field (&r, &f, &ok))
		if (f.field == 1 && f.wire == WIRE_VARINT)
			*error = (guint32) f.value;
	return ok;
}
