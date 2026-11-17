#include <math.h>

#include "posture.h"

#include "hinge-fold.h"

#define MS 1000
#define HOLD (500 * MS)

static void
test_tablet_mode_postures (void)
{
	g_assert_false (posture_is_tablet_mode (POSTURE_UNKNOWN));
	g_assert_false (posture_is_tablet_mode (POSTURE_LAPTOP));
	g_assert_false (posture_is_tablet_mode (POSTURE_FLAT));
	g_assert_true (posture_is_tablet_mode (POSTURE_TABLET));
	g_assert_true (posture_is_tablet_mode (POSTURE_STAND));
	g_assert_true (posture_is_tablet_mode (POSTURE_TENT));
}

static void
test_first_reading_commits (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	g_assert_true (posture_filter_feed (&f, 0, 330.0f, POSTURE_TENT, 3));
	g_assert_true (f.tablet);
	g_assert_cmpint (f.posture, ==, POSTURE_TENT);
	g_assert_cmpint (posture_filter_deadline (&f), ==, -1);
}

static void
test_ignored_readings (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	g_assert_false (posture_filter_feed (&f, 0, 0.0f, 0.0f, 0));       /* unreliable */
	g_assert_false (posture_filter_feed (&f, 0, 120.0f, 1.0f, 0));     /* unreliable */
	g_assert_false (posture_filter_feed (&f, 0, 120.0f, 0.0f, 3));     /* no posture */
	g_assert_false (posture_filter_feed (&f, 0, 120.0f, 6.0f, 3));     /* unknown posture */
	g_assert_false (posture_filter_feed (&f, 0, 120.0f, 1.5f, 3));     /* not a code */
	g_assert_false (posture_filter_feed (&f, 0, 400.0f, 1.0f, 3));     /* out of range */
	g_assert_false (posture_filter_feed (&f, 0, -1.0f, 1.0f, 3));
	g_assert_false (posture_filter_feed (&f, 0, NAN, 1.0f, 3));
	g_assert_false (f.have_tablet);
	g_assert_true (posture_filter_feed (&f, 0, 120.0f, 1.0f, 3));
	g_assert_false (f.tablet);
}

static void
test_hold (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 120.0f, POSTURE_LAPTOP, 3);

	g_assert_false (posture_filter_feed (&f, 1000 * MS, 205.0f, POSTURE_STAND, 3));
	g_assert_cmpint (f.posture, ==, POSTURE_STAND); /* the posture follows at once */
	g_assert_false (f.tablet);                      /* the switch waits */
	g_assert_cmpint (posture_filter_deadline (&f), ==, 1500 * MS);
	g_assert_false (posture_filter_feed (&f, 1200 * MS, 210.0f, POSTURE_STAND, 3));
	g_assert_false (posture_filter_tick (&f, 1499 * MS));
	g_assert_true (posture_filter_tick (&f, 1500 * MS));
	g_assert_true (f.tablet);
	g_assert_cmpint (posture_filter_deadline (&f), ==, -1);
	g_assert_false (posture_filter_tick (&f, 9000 * MS));
}

static void
test_hold_by_reading (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 120.0f, POSTURE_LAPTOP, 3);
	g_assert_false (posture_filter_feed (&f, 1000 * MS, 205.0f, POSTURE_STAND, 3));
	/* a reading after the hold commits without a tick */
	g_assert_true (posture_filter_feed (&f, 1600 * MS, 215.0f, POSTURE_STAND, 3));
	g_assert_true (f.tablet);
}

static void
test_flicker_cancels (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 198.0f, POSTURE_FLAT, 3);
	g_assert_false (posture_filter_feed (&f, 100 * MS, 200.5f, POSTURE_STAND, 3));
	g_assert_false (posture_filter_feed (&f, 200 * MS, 199.8f, POSTURE_FLAT, 3));
	g_assert_cmpint (posture_filter_deadline (&f), ==, -1);
	g_assert_false (posture_filter_tick (&f, 1000 * MS));
	g_assert_false (f.tablet);

	/* and the hold starts again from the next change */
	g_assert_false (posture_filter_feed (&f, 300 * MS, 200.5f, POSTURE_STAND, 3));
	g_assert_cmpint (posture_filter_deadline (&f), ==, 800 * MS);
}

static void
test_stand_tent_flicker_keeps_tablet (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 290.0f, POSTURE_STAND, 3);
	g_assert_false (posture_filter_feed (&f, 50 * MS, 292.0f, POSTURE_TENT, 3));
	g_assert_false (posture_filter_feed (&f, 100 * MS, 291.0f, POSTURE_STAND, 3));
	g_assert_cmpint (posture_filter_deadline (&f), ==, -1);
	g_assert_true (f.tablet);
}

static void
test_zero_hold (void)
{
	PostureFilter f;

	posture_filter_init (&f, 0);
	posture_filter_feed (&f, 0, 120.0f, POSTURE_LAPTOP, 3);
	g_assert_true (posture_filter_feed (&f, 1, 355.0f, POSTURE_TABLET, 3));
	g_assert_true (f.tablet);
}

/* The sequence recorded at full fold: 359.4 (3), 0.08 (1), 1.6 (1), 359.8 (3). */
static void
test_wrap_at_full_fold (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 357.9f, POSTURE_TABLET, 3);
	posture_filter_feed (&f, 100 * MS, 359.4f, POSTURE_TABLET, 3);
	g_assert_false (posture_filter_feed (&f, 200 * MS, 0.08f, POSTURE_LAPTOP, 3));
	g_assert_cmpint (f.posture, ==, POSTURE_TABLET);
	g_assert_false (posture_filter_feed (&f, 300 * MS, 1.6f, POSTURE_LAPTOP, 3));
	g_assert_cmpint (f.posture, ==, POSTURE_TABLET);
	g_assert_cmpint (posture_filter_deadline (&f), ==, -1);
	g_assert_false (posture_filter_feed (&f, 400 * MS, 359.8f, POSTURE_TABLET, 3));
	g_assert_false (posture_filter_tick (&f, 5000 * MS));
	g_assert_true (f.tablet);
}

static void
test_wrap_when_closed (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 1.0f, POSTURE_LAPTOP, 3);
	g_assert_false (posture_filter_feed (&f, 100 * MS, 359.5f, POSTURE_TABLET, 3));
	g_assert_cmpint (f.posture, ==, POSTURE_LAPTOP);
	g_assert_false (posture_filter_tick (&f, 5000 * MS));
	g_assert_false (f.tablet);
}

static void
test_no_wrap_after_a_gap (void)
{
	PostureFilter f;

	/* Readings seconds apart (the hinge sat still, or the system slept):
	 * taken as they come. */
	posture_filter_init (&f, 0);
	posture_filter_feed (&f, 0, 359.0f, POSTURE_TABLET, 3);
	g_assert_true (posture_filter_feed (&f, 3000 * MS, 20.0f, POSTURE_LAPTOP, 3));
	g_assert_false (f.tablet);
	g_assert_cmpint (f.posture, ==, POSTURE_LAPTOP);
}

/* Unreliable readings in between do not break the wrap correction. */
static void
test_wrap_across_unreliable (void)
{
	PostureFilter f;

	posture_filter_init (&f, HOLD);
	posture_filter_feed (&f, 0, 359.4f, POSTURE_TABLET, 3);
	posture_filter_feed (&f, 50 * MS, 0.0f, 0.0f, 0);
	g_assert_false (posture_filter_feed (&f, 100 * MS, 0.5f, POSTURE_LAPTOP, 3));
	g_assert_cmpint (f.posture, ==, POSTURE_TABLET);
}

/* The whole recorded fold, with readings 200 ms apart (about the pace
 * recorded). Folded laptop -> stand -> flat -> tablet -> laptop: tablet mode
 * goes on, off, on, off, and stays on through the wrap at full fold. */
static void
test_recorded_fold (void)
{
	PostureFilter f;
	gint64 now = 0;
	guint changes = 0;
	gboolean expected = FALSE;

	posture_filter_init (&f, HOLD);
	for (gsize i = 0; i < G_N_ELEMENTS (hinge_fold); i++, now += 200 * MS) {
		gboolean ticked = posture_filter_tick (&f, now);
		gboolean fed = posture_filter_feed (&f, now, hinge_fold[i].angle, hinge_fold[i].code,
						    hinge_fold[i].status);

		g_assert_false (ticked && fed);
		if (i == 0) {
			g_assert_true (fed);
			g_assert_false (f.tablet); /* starts open as a laptop */
		} else if (ticked || fed) {
			expected = !expected;
			g_assert_cmpint (f.tablet, ==, expected);
			changes++;
		}
		/* Through the wrap, the filtered posture stays tablet. */
		if (hinge_fold[i].status && hinge_fold[i].angle < 5.0f)
			g_assert_cmpint (f.posture, ==, POSTURE_TABLET);
	}
	posture_filter_tick (&f, now + HOLD);
	g_assert_cmpuint (changes, ==, 4);
	g_assert_false (f.tablet);
	g_assert_cmpint (f.posture, ==, POSTURE_LAPTOP);
}

int
main (int argc, char **argv)
{
	g_test_init (&argc, &argv, NULL);
	g_test_add_func ("/posture/tablet-mode-postures", test_tablet_mode_postures);
	g_test_add_func ("/posture/first-reading-commits", test_first_reading_commits);
	g_test_add_func ("/posture/ignored-readings", test_ignored_readings);
	g_test_add_func ("/posture/hold", test_hold);
	g_test_add_func ("/posture/hold-by-reading", test_hold_by_reading);
	g_test_add_func ("/posture/flicker-cancels", test_flicker_cancels);
	g_test_add_func ("/posture/stand-tent-flicker-keeps-tablet", test_stand_tent_flicker_keeps_tablet);
	g_test_add_func ("/posture/zero-hold", test_zero_hold);
	g_test_add_func ("/posture/wrap-at-full-fold", test_wrap_at_full_fold);
	g_test_add_func ("/posture/wrap-when-closed", test_wrap_when_closed);
	g_test_add_func ("/posture/no-wrap-after-a-gap", test_no_wrap_after_a_gap);
	g_test_add_func ("/posture/wrap-across-unreliable", test_wrap_across_unreliable);
	g_test_add_func ("/posture/recorded-fold", test_recorded_fold);
	return g_test_run ();
}
