/*
 * ideapad-83gh-posture: tablet mode for the IdeaPad 5 2-in-1 (83GH) from the
 * hinge sensor on the ADSP's sensor core, published as SW_TABLET_MODE on a
 * uinput switch (docs/sensors.md).
 *
 * The sensor only starts with its own request: message 512 carrying
 * sns_hinge_angle_config { rigid_body: [0, 1] } (display, keyboard). It then
 * sends a reading whenever the angle moves by a degree or two, and nothing
 * while the hinge is still.
 */
#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <libqmi-glib.h>
#include <libqrtr-glib.h>
#include <linux/uinput.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "posture.h"
#include "proto.h"

#define HINGE_DATA_TYPE "hinge_angle"
#define QMI_TIMEOUT_S 10

static const SscUid lookup_uid = { SSC_SUID_LOOKUP_UID, SSC_SUID_LOOKUP_UID };
static const gint32 rigid_bodies[] = { 0, 1 }; /* display, keyboard */

/* Options */
static gint opt_hold_ms = 500;
static gint opt_lookup_tries = 24;
static gint opt_lookup_interval_s = 5;
static gboolean opt_wakeup = FALSE;
static gboolean opt_dry_run = FALSE;
static gboolean opt_verbose = FALSE;

static GOptionEntry entries[] = {
	{ "hold-ms", 0, 0, G_OPTION_ARG_INT, &opt_hold_ms,
	  "How long a new tablet state must last before it is reported (default 500)", "MS" },
	{ "lookup-tries", 0, 0, G_OPTION_ARG_INT, &opt_lookup_tries,
	  "How many times to look the sensor up before giving up (default 24)", "N" },
	{ "lookup-interval", 0, 0, G_OPTION_ARG_INT, &opt_lookup_interval_s,
	  "Seconds between lookups (default 5)", "S" },
	{ "wakeup", 0, 0, G_OPTION_ARG_NONE, &opt_wakeup,
	  "Ask for wake-up delivery: readings wake the system from suspend", NULL },
	{ "dry-run", 0, 0, G_OPTION_ARG_NONE, &opt_dry_run,
	  "Do not create the uinput switch; only log", NULL },
	{ "verbose", 'v', 0, G_OPTION_ARG_NONE, &opt_verbose,
	  "Log every reading", NULL },
	{ NULL }
};

typedef struct {
	GMainLoop *loop;
	int exit_code;

	QrtrBus *bus;
	QmiDevice *device;
	QmiClientSsc *client;

	gboolean have_uid;
	SscUid uid;
	gboolean enabled;
	gint lookups;
	guint lookup_source;

	PostureFilter filter;
	Posture logged_posture;
	guint tick_source;

	int uinput_fd;
	gboolean stopping;
} Daemon;

static void stop (Daemon *d, int exit_code);

/* --- uinput --- */

static int
uinput_open (void)
{
	struct uinput_setup setup = { 0 };
	int fd = open ("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);

	if (fd < 0)
		return -errno;
	if (ioctl (fd, UI_SET_EVBIT, EV_SW) < 0 || ioctl (fd, UI_SET_SWBIT, SW_TABLET_MODE) < 0)
		goto fail;

	setup.id.bustype = BUS_VIRTUAL;
	setup.id.vendor = 0x17aa; /* Lenovo */
	setup.id.product = 0x83a0;
	g_strlcpy (setup.name, "IdeaPad 83GH tablet mode switch", UINPUT_MAX_NAME_SIZE);
	if (ioctl (fd, UI_DEV_SETUP, &setup) < 0 || ioctl (fd, UI_DEV_CREATE) < 0)
		goto fail;
	return fd;

fail: {
	int e = errno;
	close (fd);
	return -e;
}
}

static void
uinput_report (Daemon *d, gboolean tablet)
{
	struct input_event ev[2] = { 0 };

	if (d->uinput_fd < 0)
		return;
	ev[0].type = EV_SW;
	ev[0].code = SW_TABLET_MODE;
	ev[0].value = tablet;
	ev[1].type = EV_SYN;
	ev[1].code = SYN_REPORT;
	if (write (d->uinput_fd, ev, sizeof ev) != sizeof ev)
		g_warning ("Writing the tablet mode switch failed: %s", g_strerror (errno));
}

static void
publish (Daemon *d)
{
	g_message ("Tablet mode %s (%s)", d->filter.tablet ? "on" : "off",
		   posture_name (d->filter.posture));
	uinput_report (d, d->filter.tablet);
}

/* --- Debounce timer --- */

static gboolean tick_cb (gpointer user_data);

static void
schedule_tick (Daemon *d)
{
	gint64 deadline = posture_filter_deadline (&d->filter);

	g_clear_handle_id (&d->tick_source, g_source_remove);
	if (deadline < 0)
		return;
	gint64 delay_ms = (deadline - g_get_monotonic_time () + 999) / 1000;
	d->tick_source = g_timeout_add (MAX (delay_ms, 0), tick_cb, d);
}

static gboolean
tick_cb (gpointer user_data)
{
	Daemon *d = user_data;

	d->tick_source = 0;
	if (posture_filter_tick (&d->filter, g_get_monotonic_time ()))
		publish (d);
	schedule_tick (d);
	return G_SOURCE_REMOVE;
}

/* --- Sending --- */

static void
control_ready (QmiClientSsc *client, GAsyncResult *res, gpointer user_data)
{
	g_autoptr (GError) error = NULL;
	g_autoptr (QmiMessageSscControlOutput) output = NULL;
	Daemon *d = user_data;

	output = qmi_client_ssc_control_finish (client, res, &error);
	if (!output || !qmi_message_ssc_control_output_get_result (output, &error)) {
		g_warning ("Request to the sensor core failed: %s", error->message);
		if (!d->stopping)
			stop (d, EXIT_FAILURE);
	}
}

static void
send_request (Daemon *d, SscUid uid, guint32 msg_id, GByteArray *payload,
	      GAsyncReadyCallback callback)
{
	g_autoptr (GError) error = NULL;
	g_autoptr (QmiMessageSscControlInput) input = qmi_message_ssc_control_input_new ();
	GByteArray *req = ssc_encode_request (uid, msg_id,
					      opt_wakeup ? SSC_DELIVERY_WAKEUP : SSC_DELIVERY_NO_WAKEUP,
					      payload ? payload->data : NULL,
					      payload ? payload->len : 0);
	GArray *data = g_array_sized_new (FALSE, FALSE, 1, req->len);

	g_array_append_vals (data, req->data, req->len);
	g_byte_array_unref (req);
	if (payload)
		g_byte_array_unref (payload);

	if (!qmi_message_ssc_control_input_set_report_type (input, QMI_SSC_REPORT_TYPE_LARGE, &error) ||
	    !qmi_message_ssc_control_input_set_data (input, data, &error)) {
		g_warning ("Building the request failed: %s", error->message);
		g_array_unref (data);
		stop (d, EXIT_FAILURE);
		return;
	}
	g_array_unref (data);

	qmi_client_ssc_control (d->client, input, QMI_TIMEOUT_S, NULL, callback, d);
}

static gboolean
lookup_cb (gpointer user_data)
{
	Daemon *d = user_data;

	if (d->have_uid) {
		d->lookup_source = 0;
		return G_SOURCE_REMOVE;
	}
	if (d->lookups++ >= opt_lookup_tries) {
		g_warning ("The sensor core did not offer '%s' after %d lookups", HINGE_DATA_TYPE, opt_lookup_tries);
		d->lookup_source = 0;
		stop (d, EXIT_FAILURE);
		return G_SOURCE_REMOVE;
	}
	g_debug ("Looking up '%s' (%d)", HINGE_DATA_TYPE, d->lookups);
	send_request (d, lookup_uid, SSC_MSG_SUID_REQUEST, ssc_encode_suid_lookup (HINGE_DATA_TYPE),
		      (GAsyncReadyCallback) control_ready);
	return G_SOURCE_CONTINUE;
}

static void
enable_hinge (Daemon *d)
{
	g_message ("Subscribing to the hinge sensor (%s delivery)", opt_wakeup ? "wake-up" : "no-wake-up");
	send_request (d, d->uid, SSC_MSG_HINGE_CONFIG,
		      ssc_encode_hinge_config (rigid_bodies, G_N_ELEMENTS (rigid_bodies)),
		      (GAsyncReadyCallback) control_ready);
	d->enabled = TRUE;
}

/* --- Receiving --- */

static void
handle_event (SscUid uid, const SscEvent *ev, gpointer user_data)
{
	Daemon *d = user_data;

	if (uid.low == lookup_uid.low && uid.high == lookup_uid.high) {
		if (ev->msg_id != SSC_MSG_SUID_EVENT || d->have_uid)
			return;
		if (!ssc_decode_suid_event (ev->payload, ev->payload_len, &d->uid)) {
			g_debug ("The sensor core has no '%s' yet", HINGE_DATA_TYPE);
			return;
		}
		d->have_uid = TRUE;
		g_clear_handle_id (&d->lookup_source, g_source_remove);
		enable_hinge (d);
		return;
	}

	if (!d->have_uid || uid.low != d->uid.low || uid.high != d->uid.high)
		return;

	if (ev->msg_id == SSC_MSG_ERROR_EVENT) {
		guint32 code = 0;
		ssc_decode_error_event (ev->payload, ev->payload_len, &code);
		g_warning ("The hinge sensor refused the request (error %u)", code);
		stop (d, EXIT_FAILURE);
		return;
	}
	if (ev->msg_id != SSC_MSG_SENSOR_EVENT)
		return;

	gfloat v[2];
	gsize n;
	guint32 status;
	if (!ssc_decode_sensor_event (ev->payload, ev->payload_len, v, 2, &n, &status) || n < 2) {
		g_warning ("Malformed hinge reading");
		return;
	}
	if (opt_verbose)
		g_message ("Reading: %.1f degrees, code %.0f, status %u", v[0], v[1], status);

	if (posture_filter_feed (&d->filter, g_get_monotonic_time (), v[0], v[1], status))
		publish (d);
	else if (d->filter.posture != d->logged_posture)
		g_message ("Posture %s", posture_name (d->filter.posture));
	d->logged_posture = d->filter.posture;
	schedule_tick (d);
}

static void
handle_report (Daemon *d, GArray *data)
{
	if (!ssc_decode_response ((const guint8 *) data->data, data->len, handle_event, d))
		g_warning ("Malformed report from the sensor core");
}

static void
report_large (QmiClientSsc *client, QmiIndicationSscReportLargeOutput *output, gpointer user_data)
{
	GArray *data = NULL;

	if (qmi_indication_ssc_report_large_output_get_data (output, &data, NULL))
		handle_report (user_data, data);
}

static void
report_small (QmiClientSsc *client, QmiIndicationSscReportSmallOutput *output, gpointer user_data)
{
	GArray *data = NULL;

	if (qmi_indication_ssc_report_small_output_get_data (output, &data, NULL))
		handle_report (user_data, data);
}

/* --- Setting up --- */

static void
allocate_ready (QmiDevice *device, GAsyncResult *res, gpointer user_data)
{
	g_autoptr (GError) error = NULL;
	Daemon *d = user_data;
	QmiClient *client = qmi_device_allocate_client_finish (device, res, &error);

	if (!client) {
		g_warning ("Allocating an SSC client failed: %s", error->message);
		stop (d, EXIT_FAILURE);
		return;
	}
	d->client = QMI_CLIENT_SSC (client);
	g_signal_connect (d->client, "report-small", G_CALLBACK (report_small), d);
	g_signal_connect (d->client, "report-large", G_CALLBACK (report_large), d);

	lookup_cb (d);
	d->lookup_source = g_timeout_add_seconds (opt_lookup_interval_s, lookup_cb, d);
}

static void
open_ready (QmiDevice *device, GAsyncResult *res, gpointer user_data)
{
	g_autoptr (GError) error = NULL;
	Daemon *d = user_data;

	if (!qmi_device_open_finish (device, res, &error)) {
		g_warning ("Opening the QMI device failed: %s", error->message);
		stop (d, EXIT_FAILURE);
		return;
	}
	qmi_device_allocate_client (device, QMI_SERVICE_SSC, QMI_CID_NONE, QMI_TIMEOUT_S, NULL,
				    (GAsyncReadyCallback) allocate_ready, d);
}

static void
device_removed (QmiDevice *device, gpointer user_data)
{
	g_warning ("The sensor core went away");
	stop (user_data, EXIT_FAILURE);
}

static void
device_ready (GObject *source, GAsyncResult *res, gpointer user_data)
{
	g_autoptr (GError) error = NULL;
	Daemon *d = user_data;

	d->device = qmi_device_new_finish (res, &error);
	if (!d->device) {
		g_warning ("Creating the QMI device failed: %s", error->message);
		stop (d, EXIT_FAILURE);
		return;
	}
	g_signal_connect (d->device, QMI_DEVICE_SIGNAL_REMOVED, G_CALLBACK (device_removed), d);
	qmi_device_open (d->device, QMI_DEVICE_OPEN_FLAGS_AUTO | QMI_DEVICE_OPEN_FLAGS_EXPECT_INDICATIONS,
			 QMI_TIMEOUT_S, NULL, (GAsyncReadyCallback) open_ready, d);
}

static void
bus_ready (GObject *source, GAsyncResult *res, gpointer user_data)
{
	g_autoptr (GError) error = NULL;
	Daemon *d = user_data;

	d->bus = qrtr_bus_new_finish (res, &error);
	if (!d->bus) {
		g_warning ("The QRTR bus is unavailable: %s", error->message);
		stop (d, EXIT_FAILURE);
		return;
	}
	for (GList *l = qrtr_bus_peek_nodes (d->bus); l; l = l->next) {
		QrtrNode *node = l->data;
		if (qrtr_node_lookup_port (node, QMI_SERVICE_SSC) >= 0) {
			qmi_device_new_from_node (node, NULL, device_ready, d);
			return;
		}
	}
	g_warning ("No QRTR node offers the sensor core (QMI service %d)", QMI_SERVICE_SSC);
	stop (d, EXIT_FAILURE);
}

/* --- Stopping --- */

static void
release_ready (QmiDevice *device, GAsyncResult *res, gpointer user_data)
{
	Daemon *d = user_data;

	qmi_device_release_client_finish (device, res, NULL);
	g_main_loop_quit (d->loop);
}

static void
release_client (Daemon *d)
{
	qmi_device_release_client (d->device, QMI_CLIENT (d->client), QMI_DEVICE_RELEASE_CLIENT_FLAGS_RELEASE_CID,
				   1, NULL, (GAsyncReadyCallback) release_ready, d);
}

static void
disable_ready (QmiClientSsc *client, GAsyncResult *res, gpointer user_data)
{
	g_autoptr (QmiMessageSscControlOutput) output = qmi_client_ssc_control_finish (client, res, NULL);

	(void) output;
	release_client (user_data);
}

static gboolean
force_quit (gpointer user_data)
{
	Daemon *d = user_data;

	g_main_loop_quit (d->loop);
	return G_SOURCE_REMOVE;
}

static void
stop (Daemon *d, int exit_code)
{
	if (d->stopping)
		return;
	d->stopping = TRUE;
	d->exit_code = exit_code;
	g_clear_handle_id (&d->lookup_source, g_source_remove);
	g_clear_handle_id (&d->tick_source, g_source_remove);

	if (d->client && d->enabled) {
		/* Unsubscribe, so that the DSP stops sampling for nobody. */
		send_request (d, d->uid, SSC_MSG_DISABLE, NULL, (GAsyncReadyCallback) disable_ready);
		g_timeout_add_seconds (3, force_quit, d);
	} else if (d->client) {
		release_client (d);
		g_timeout_add_seconds (3, force_quit, d);
	} else {
		g_idle_add (force_quit, d);
	}
}

static gboolean
on_signal (gpointer user_data)
{
	g_message ("Stopping");
	stop (user_data, EXIT_SUCCESS);
	return G_SOURCE_CONTINUE;
}

int
main (int argc, char **argv)
{
	g_autoptr (GError) error = NULL;
	g_autoptr (GOptionContext) context = g_option_context_new ("- tablet mode from the 83GH hinge sensor");
	Daemon d = { .uinput_fd = -1 };

	g_option_context_add_main_entries (context, entries, NULL);
	if (!g_option_context_parse (context, &argc, &argv, &error)) {
		g_printerr ("%s\n", error->message);
		return 2;
	}
	if (opt_hold_ms < 0 || opt_lookup_tries < 1 || opt_lookup_interval_s < 1) {
		g_printerr ("Invalid option value\n");
		return 2;
	}

	posture_filter_init (&d.filter, (gint64) opt_hold_ms * 1000);

	if (!opt_dry_run) {
		d.uinput_fd = uinput_open ();
		if (d.uinput_fd < 0) {
			g_printerr ("Cannot create the uinput switch: %s\n", g_strerror (-d.uinput_fd));
			return EXIT_FAILURE;
		}
	}

	d.loop = g_main_loop_new (NULL, FALSE);
	g_unix_signal_add (SIGTERM, on_signal, &d);
	g_unix_signal_add (SIGINT, on_signal, &d);

	qrtr_bus_new (1000, NULL, bus_ready, &d);
	g_main_loop_run (d.loop);

	/* The QRTR socket closes with the process, which ends the client. */
	g_clear_object (&d.client);
	g_clear_object (&d.device);
	g_clear_object (&d.bus);
	if (d.uinput_fd >= 0) {
		ioctl (d.uinput_fd, UI_DEV_DESTROY);
		close (d.uinput_fd);
	}
	g_main_loop_unref (d.loop);
	return d.exit_code;
}
