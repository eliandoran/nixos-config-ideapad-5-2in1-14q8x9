#include "posture.h"

#include <math.h>

/* Readings further apart than this are not compared for a wrap. */
#define WRAP_WINDOW_US (2 * G_USEC_PER_SEC)
/* An angle this close to one end, following one this close to the other end,
 * is the sensor wrapping round, not the hinge moving. Real movement arrives
 * every one or two degrees. */
#define WRAP_MARGIN 60.0f

const gchar *
posture_name (Posture posture)
{
	switch (posture) {
	case POSTURE_LAPTOP:
		return "laptop";
	case POSTURE_FLAT:
		return "flat";
	case POSTURE_TABLET:
		return "tablet";
	case POSTURE_STAND:
		return "stand";
	case POSTURE_TENT:
		return "tent";
	default:
		return "unknown";
	}
}

gboolean
posture_is_tablet_mode (Posture posture)
{
	return posture == POSTURE_TABLET || posture == POSTURE_STAND || posture == POSTURE_TENT;
}

void
posture_filter_init (PostureFilter *f, gint64 hold_us)
{
	*f = (PostureFilter) { .hold_us = hold_us };
}

gboolean
posture_filter_tick (PostureFilter *f, gint64 now_us)
{
	if (!f->pending || now_us - f->pending_since_us < f->hold_us)
		return FALSE;
	f->pending = FALSE;
	f->tablet = !f->tablet;
	return TRUE;
}

gint64
posture_filter_deadline (const PostureFilter *f)
{
	return f->pending ? f->pending_since_us + f->hold_us : -1;
}

gboolean
posture_filter_feed (PostureFilter *f, gint64 now_us, gfloat angle, gfloat code, guint32 status)
{
	Posture posture;
	gboolean tablet;

	/* Status 0 is "unreliable": the angle and code are zeros, not data. */
	if (status == 0 || !isfinite (angle) || angle < 0.0f || angle > 360.0f)
		return FALSE;
	if (code < POSTURE_LAPTOP || code > POSTURE_TENT || code != floorf (code))
		return FALSE;
	posture = (Posture) code;

	if (f->have_last && now_us - f->last_time_us <= WRAP_WINDOW_US) {
		if (f->last_angle >= 360.0f - WRAP_MARGIN && angle <= WRAP_MARGIN) {
			/* past full fold: still tablet */
			angle += 360.0f;
			posture = POSTURE_TABLET;
		} else if (f->last_angle <= WRAP_MARGIN && angle >= 360.0f - WRAP_MARGIN) {
			/* below closed: still laptop */
			angle -= 360.0f;
			posture = POSTURE_LAPTOP;
		}
	}
	f->have_last = TRUE;
	f->last_time_us = now_us;
	f->last_angle = angle;
	f->posture = posture;

	tablet = posture_is_tablet_mode (posture);
	if (!f->have_tablet) {
		f->have_tablet = TRUE;
		f->tablet = tablet;
		return TRUE;
	}
	if (tablet == f->tablet) {
		f->pending = FALSE;
		return FALSE;
	}
	if (!f->pending) {
		f->pending = TRUE;
		f->pending_since_us = now_us;
	}
	return posture_filter_tick (f, now_us);
}
