/*
 * Turns the hinge sensor's readings into a debounced tablet-mode state.
 *
 * Each reading carries the hinge angle (0 to 360 degrees), a posture code and
 * a sample status. Measured on the 83GH (docs/sensors.md):
 *
 * - The codes are those of the embedded controller's mode register:
 *   1 laptop, 2 flat, 3 tablet, 4 stand, 5 tent.
 * - About one reading in seventeen has status 0 with angle and code 0.
 * - At full fold the angle wraps to a few degrees with code 1 (laptop) for a
 *   reading or two, then returns to about 359 with code 3.
 * - Near a threshold the code can alternate for a moment (stand/flat at
 *   200 degrees).
 *
 * Pure: time comes in from the caller, in microseconds.
 */
#pragma once

#include <glib.h>

typedef enum {
	POSTURE_UNKNOWN = 0,
	POSTURE_LAPTOP = 1,
	POSTURE_FLAT = 2,
	POSTURE_TABLET = 3,
	POSTURE_STAND = 4,
	POSTURE_TENT = 5,
} Posture;

const gchar *posture_name (Posture posture);

/* Tablet, stand and tent: the keyboard faces away or down and cannot be used. */
gboolean posture_is_tablet_mode (Posture posture);

typedef struct {
	gint64 hold_us;            /* how long a new tablet state must last */

	gboolean have_last;
	gint64 last_time_us;
	gfloat last_angle;         /* unwrapped: may be above 360 or below 0 */

	Posture posture;           /* latest accepted, not debounced */

	gboolean tablet;           /* committed state */
	gboolean have_tablet;      /* FALSE until the first accepted reading */
	gboolean pending;          /* a different state is waiting for its hold */
	gint64 pending_since_us;
} PostureFilter;

void posture_filter_init (PostureFilter *f, gint64 hold_us);

/*
 * Feeds one reading. Returns TRUE if the committed tablet state changed (it
 * does at once for the first accepted reading, so that the state is known
 * from the start). A reading that is ignored changes nothing.
 */
gboolean posture_filter_feed (PostureFilter *f, gint64 now_us, gfloat angle,
			      gfloat code, guint32 status);

/* Commits a pending state whose hold has passed. TRUE if the state changed. */
gboolean posture_filter_tick (PostureFilter *f, gint64 now_us);

/* When posture_filter_tick() should next run, or -1 if nothing is pending. */
gint64 posture_filter_deadline (const PostureFilter *f);
