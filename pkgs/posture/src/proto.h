/*
 * The few protobuf messages the daemon exchanges with the ADSP's sensor core,
 * encoded and decoded by hand: five small messages do not justify generated
 * code and a protobuf runtime.
 *
 * Field numbers and message ids are those used by libssc (its .proto files and
 * private headers) and, for the hinge sensor, by the sns_hinge_angle.proto
 * descriptor in Qualcomm's Windows sensor driver (docs/sensors.md).
 */
#pragma once

#include <glib.h>

/* The sensor that answers SUID lookups. */
#define SSC_SUID_LOOKUP_UID 0xABABABABABABABABULL

#define SSC_MSG_SUID_REQUEST 512     /* to the lookup sensor */
#define SSC_MSG_SUID_EVENT 768       /* from the lookup sensor */
#define SSC_MSG_HINGE_CONFIG 512     /* sns_hinge_angle_config */
#define SSC_MSG_DISABLE 10           /* stop this client's stream */
#define SSC_MSG_ERROR_EVENT 130      /* sns_std_error_event */
#define SSC_MSG_SENSOR_EVENT 1025    /* sns_std_sensor_event */

#define SSC_PROCESSOR_APSS 1
#define SSC_DELIVERY_WAKEUP 0
#define SSC_DELIVERY_NO_WAKEUP 1

typedef struct {
	guint64 low;
	guint64 high;
} SscUid;

/* Requests. Each returns a newly allocated buffer. */
GByteArray *ssc_encode_request (SscUid uid, guint32 msg_id, guint32 delivery,
				const guint8 *payload, gsize payload_len);
GByteArray *ssc_encode_suid_lookup (const gchar *data_type);
/* sns_hinge_angle_config { repeated int32 rigid_body = 1; } */
GByteArray *ssc_encode_hinge_config (const gint32 *rigid_bodies, gsize n);

/* One event of a response, pointing into the response buffer. */
typedef struct {
	guint32 msg_id;
	guint64 timestamp;
	const guint8 *payload;
	gsize payload_len;
} SscEvent;

typedef void (*SscEventFunc) (SscUid uid, const SscEvent *event, gpointer user_data);

/* Calls func for every event in an SscClientResponse. FALSE if malformed. */
gboolean ssc_decode_response (const guint8 *buf, gsize len, SscEventFunc func, gpointer user_data);

/* The first sensor of an SUID event. FALSE if malformed or empty. */
gboolean ssc_decode_suid_event (const guint8 *buf, gsize len, SscUid *uid);

/* sns_std_sensor_event: up to max_values floats, and the sample status
 * (0 unreliable to 3 high accuracy; 0 when absent). FALSE if malformed. */
gboolean ssc_decode_sensor_event (const guint8 *buf, gsize len, gfloat *values,
				  gsize max_values, gsize *n_values, guint32 *status);

/* sns_std_error_event: the error code. FALSE if malformed. */
gboolean ssc_decode_error_event (const guint8 *buf, gsize len, guint32 *error);
