/* SPDX-License-Identifier: LGPL-2.1-or-later */
#define FP_COMPONENT "egiset580"

#include "drivers_api.h"
#include <signal.h>
#include <string.h>

#define WORKER "/usr/lib/xperia5-fingerprint/et580-worker"
#define STAGES 20

struct _FpiDeviceEgiset580
{
  FpDevice parent;
  GSubprocess *worker;
  GPtrArray *prints;
  gchar *result;
  guint enroll_stage;
  gboolean invalid_output;
};

G_DECLARE_FINAL_TYPE (FpiDeviceEgiset580, fpi_device_egiset580, FPI, DEVICE_EGISET580, FpDevice)
G_DEFINE_TYPE (FpiDeviceEgiset580, fpi_device_egiset580, FP_TYPE_DEVICE)

static const FpIdEntry id_table[] = {
  { .udev_types = FPI_DEVICE_UDEV_SUBTYPE_TEE, .tee_parent = "qcom_qseecom_tee" },
  { .udev_types = 0 },
};

static gboolean
parse_number (const gchar *value, guint32 maximum, guint32 *number)
{
  guint64 parsed;

  if (!g_ascii_isdigit (*value) || strspn (value, "0123456789") != strlen (value))
    return FALSE;

  if (!g_ascii_string_to_unsigned (value, 10, 0, maximum, &parsed, NULL))
    return FALSE;

  *number = parsed;
  return TRUE;
}

static guint32
print_id (FpPrint *print)
{
  g_autoptr(GVariant) data = NULL;

  g_object_get (print, "fpi-data", &data, NULL);
  return data && g_variant_is_of_type (data, G_VARIANT_TYPE_UINT32)
         ? g_variant_get_uint32 (data) : 0;
}

static FpPrint *
find_match (FpiDeviceEgiset580 *self, guint32 id)
{
  for (guint i = 0; i < self->prints->len; i++)
    {
      FpPrint *print = g_ptr_array_index (self->prints, i);

      if (print_id (print) == id)
        return print;
    }
  return NULL;
}

static void
report_result (FpiDeviceEgiset580 *self, const gchar *result)
{
  FpDevice *device = FP_DEVICE (self);
  guint32 id = 0;
  FpPrint *match = NULL;

  if (result)
    {
      switch (fpi_device_get_current_action (device))
        {
        case FPI_DEVICE_ACTION_PROBE:
          if (g_str_equal (result, "AVAILABLE"))
            {
              fpi_device_probe_complete (device, "sony-bahamut-et580", NULL, NULL);
              return;
            }
          break;

        case FPI_DEVICE_ACTION_ENROLL:
          if (g_str_has_prefix (result, "ENROLLED ") &&
              parse_number (result + 9, G_MAXUINT32, &id) && id != 0)
            {
              FpPrint *print;

              fpi_device_get_enroll_data (device, &print);
              fpi_print_set_type (print, FPI_PRINT_RAW);
              fpi_print_set_device_stored (print, TRUE);
              g_object_set (print, "fpi-data", g_variant_new_uint32 (id), NULL);
              fpi_device_enroll_complete (device, g_object_ref (print), NULL);
              return;
            }
          break;

        case FPI_DEVICE_ACTION_VERIFY:
        case FPI_DEVICE_ACTION_IDENTIFY:
          if (g_str_equal (result, "RETRY_SCAN"))
            {
              GError *retry = fpi_device_retry_new (FP_DEVICE_RETRY_GENERAL);

              if (fpi_device_get_current_action (device) == FPI_DEVICE_ACTION_VERIFY)
                {
                  fpi_device_verify_report (device, FPI_MATCH_ERROR, NULL, retry);
                  fpi_device_verify_complete (device, NULL);
                }
              else
                {
                  fpi_device_identify_report (device, NULL, NULL, retry);
                  fpi_device_identify_complete (device, NULL);
                }
              return;
            }
          if (g_str_has_prefix (result, "MATCH ") &&
              parse_number (result + 6, G_MAXUINT32, &id) && id != 0)
            match = find_match (self, id);

          if (match || g_str_equal (result, "NO_MATCH"))
            {
              if (fpi_device_get_current_action (device) == FPI_DEVICE_ACTION_VERIFY)
                {
                  fpi_device_verify_report (device, match ? FPI_MATCH_SUCCESS : FPI_MATCH_FAIL,
                                            NULL, NULL);
                  fpi_device_verify_complete (device, NULL);
                }
              else
                {
                  fpi_device_identify_report (device, match, NULL, NULL);
                  fpi_device_identify_complete (device, NULL);
                }
              return;
            }
          break;

        case FPI_DEVICE_ACTION_DELETE:
          if (g_str_equal (result, "DELETED"))
            {
              fpi_device_delete_complete (device, NULL);
              return;
            }
          break;

        case FPI_DEVICE_ACTION_NONE:
        case FPI_DEVICE_ACTION_OPEN:
        case FPI_DEVICE_ACTION_CLOSE:
        case FPI_DEVICE_ACTION_CAPTURE:
        case FPI_DEVICE_ACTION_LIST:
        case FPI_DEVICE_ACTION_CLEAR_STORAGE:
          break;
        }
    }

  fpi_device_action_error (device, fpi_device_error_new_msg (FP_DEVICE_ERROR_PROTO,
                                                            "Invalid ET580 worker response"));
}

static void
worker_exited (GObject *process, GAsyncResult *task, gpointer user_data)
{
  g_autoptr(FpDevice) device = user_data;
  FpiDeviceEgiset580 *self = FPI_DEVICE_EGISET580 (device);
  g_autoptr(GError) error = NULL;
  g_autofree gchar *result = g_steal_pointer (&self->result);
  g_autoptr(GPtrArray) prints = g_steal_pointer (&self->prints);

  g_subprocess_wait_check_finish (G_SUBPROCESS (process), task, &error);
  g_clear_object (&self->worker);
  fpi_device_report_finger_status (device, FP_FINGER_STATUS_NONE);

  if (fpi_device_action_is_cancelled (device))
    fpi_device_action_error (device, g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CANCELLED,
                                                        "ET580 operation cancelled"));
  else if (error)
    fpi_device_action_error (device,
                             fpi_device_error_new_msg (FP_DEVICE_ERROR_GENERAL,
                                                       "ET580 worker failed: %s", error->message));
  else
    {
      self->prints = g_steal_pointer (&prints);
      report_result (self, self->invalid_output ? NULL : result);
      g_clear_pointer (&self->prints, g_ptr_array_unref);
    }
}

static void
worker_line (GObject *stream, GAsyncResult *task, gpointer user_data)
{
  g_autoptr(FpDevice) device = user_data;
  FpiDeviceEgiset580 *self = FPI_DEVICE_EGISET580 (device);
  g_autoptr(GError) error = NULL;
  gsize length;
  guint32 percentage;
  g_autofree gchar *line = g_data_input_stream_read_line_finish_utf8 (G_DATA_INPUT_STREAM (stream),
                                                                     task, &length, &error);

  if (!line)
    {
      if (error)
        {
          self->invalid_output = TRUE;
          g_subprocess_send_signal (self->worker, SIGTERM);
        }
      g_subprocess_wait_check_async (self->worker, NULL, worker_exited, g_object_ref (device));
      return;
    }

  if (!fpi_device_action_is_cancelled (device))
    {
      if (self->result || strlen (line) != length)
        self->invalid_output = TRUE;
      else if (g_str_equal (line, "READY"))
        fpi_device_report_finger_status (device, FP_FINGER_STATUS_NEEDED);
      else if (g_str_equal (line, "TOUCH"))
        fpi_device_report_finger_status (device, FP_FINGER_STATUS_PRESENT);
      else if (g_str_has_prefix (line, "PROGRESS ") &&
               fpi_device_get_current_action (device) == FPI_DEVICE_ACTION_ENROLL &&
               parse_number (line + 9, 100, &percentage))
        {
          self->enroll_stage = MIN (percentage * STAGES / 100, STAGES - 1);
          fpi_device_enroll_progress (device, self->enroll_stage, NULL, NULL);
        }
      else if (g_str_has_prefix (line, "RETRY "))
        {
          if (fpi_device_get_current_action (device) == FPI_DEVICE_ACTION_ENROLL)
            fpi_device_enroll_progress (device, self->enroll_stage, NULL,
                                        fpi_device_retry_new (FP_DEVICE_RETRY_GENERAL));
        }
      else
        self->result = g_steal_pointer (&line);
    }

  g_data_input_stream_read_line_async (G_DATA_INPUT_STREAM (stream), G_PRIORITY_DEFAULT, NULL,
                                       worker_line, g_object_ref (device));
}

static void
run_worker (FpDevice *device, const gchar *operation, const gchar *username, GPtrArray *prints)
{
  FpiDeviceEgiset580 *self = FPI_DEVICE_EGISET580 (device);
  g_autoptr(GPtrArray) args = g_ptr_array_new_with_free_func (g_free);
  g_autoptr(GDataInputStream) stream = NULL;
  g_autoptr(GError) error = NULL;

  g_ptr_array_add (args, g_strdup (WORKER));
  g_ptr_array_add (args, g_strdup (operation));
  if (username)
    g_ptr_array_add (args, g_strdup (username));
  if (prints)
    {
      for (guint i = 0; i < prints->len; i++)
        {
          FpPrint *print = g_ptr_array_index (prints, i);
          guint32 id = print_id (print);

          if (id == 0 || g_strcmp0 (username, fp_print_get_username (print)) != 0)
            {
              fpi_device_action_error (device, fpi_device_error_new (FP_DEVICE_ERROR_DATA_INVALID));
              return;
            }
          g_ptr_array_add (args, g_strdup_printf ("%u", id));
        }
    }
  g_ptr_array_add (args, NULL);

  self->worker = g_subprocess_newv ((const gchar * const *) args->pdata,
                                  G_SUBPROCESS_FLAGS_STDOUT_PIPE, &error);
  if (!self->worker)
    {
      fpi_device_action_error (device, g_steal_pointer (&error));
      return;
    }

  self->invalid_output = FALSE;
  self->enroll_stage = 0;
  self->prints = prints ? g_ptr_array_ref (prints) : NULL;
  stream = g_data_input_stream_new (g_subprocess_get_stdout_pipe (self->worker));
  g_data_input_stream_read_line_async (stream, G_PRIORITY_DEFAULT, NULL,
                                       worker_line, g_object_ref (device));
}

static void
probe (FpDevice *device)
{
  g_autofree gchar *compatible = NULL;
  gsize length = 0;
  const gchar *end;

  if (g_file_get_contents ("/proc/device-tree/compatible", &compatible, &length, NULL))
    {
      end = compatible + length;
      for (const gchar *entry = compatible; entry < end; entry += strlen (entry) + 1)
        {
          if (g_str_equal (entry, "sony,bahamut-generic") || g_str_equal (entry, "sony,bahamut"))
            {
              run_worker (device, "probe", NULL, NULL);
              return;
            }
        }
    }

  fpi_device_action_error (device, fpi_device_error_new (FP_DEVICE_ERROR_NOT_SUPPORTED));
}

static void
open_device (FpDevice *device)
{
  fpi_device_open_complete (device, NULL);
}

static void
close_device (FpDevice *device)
{
  fpi_device_close_complete (device, NULL);
}

static void
print_operation (FpDevice *device, const gchar *operation, FpPrint *first, GPtrArray *prints)
{
  const gchar *username = first ? fp_print_get_username (first) : NULL;

  if (!username || !*username)
    {
      fpi_device_action_error (device, fpi_device_error_new (FP_DEVICE_ERROR_DATA_INVALID));
      return;
    }

  run_worker (device, operation, username, prints);
}

static void
enroll (FpDevice *device)
{
  FpPrint *print;

  fpi_device_get_enroll_data (device, &print);
  print_operation (device, "enroll", print, NULL);
}

static void
verify (FpDevice *device)
{
  g_autoptr(GPtrArray) prints = g_ptr_array_new ();
  FpPrint *print;

  fpi_device_get_verify_data (device, &print);
  g_ptr_array_add (prints, print);
  print_operation (device, "identify", print, prints);
}

static void
identify (FpDevice *device)
{
  GPtrArray *prints;

  fpi_device_get_identify_data (device, &prints);
  if (prints->len == 0)
    {
      fpi_device_identify_report (device, NULL, NULL, NULL);
      fpi_device_identify_complete (device, NULL);
      return;
    }

  print_operation (device, "identify", g_ptr_array_index (prints, 0), prints);
}

static void
delete_print (FpDevice *device)
{
  g_autoptr(GPtrArray) prints = g_ptr_array_new ();
  FpPrint *print;

  fpi_device_get_delete_data (device, &print);
  g_ptr_array_add (prints, print);
  print_operation (device, "delete", print, prints);
}

static void
cancel (FpDevice *device)
{
  FpiDeviceEgiset580 *self = FPI_DEVICE_EGISET580 (device);

  if (self->worker)
    g_subprocess_send_signal (self->worker, SIGTERM);
}

static void
suspend (FpDevice *device)
{
  fpi_device_suspend_complete (device, fpi_device_error_new (FP_DEVICE_ERROR_NOT_SUPPORTED));
}

static void
fpi_device_egiset580_init (FpiDeviceEgiset580 *self)
{
}

static void
fpi_device_egiset580_class_init (FpiDeviceEgiset580Class *klass)
{
  FpDeviceClass *device = FP_DEVICE_CLASS (klass);

  device->id = "egiset580";
  device->full_name = "Egis ET580";
  device->type = FP_DEVICE_TYPE_UDEV;
  device->scan_type = FP_SCAN_TYPE_PRESS;
  device->nr_enroll_stages = STAGES;
  /* The contact sensor waits in detect mode between 20 enrollment samples. */
  device->temp_hot_seconds = 5 * 60;
  device->temp_cold_seconds = 9 * 60;
  device->id_table = id_table;
  device->probe = probe;
  device->open = open_device;
  device->close = close_device;
  device->enroll = enroll;
  device->verify = verify;
  device->identify = identify;
  device->delete = delete_print;
  device->cancel = cancel;
  device->suspend = suspend;
  fpi_device_class_auto_initialize_features (device);
}
