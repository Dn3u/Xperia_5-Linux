/* SPDX-License-Identifier: BSD-2-Clause */
#include "qsee-rpmb-read-only.h"
#include "qsee_supplicant.h"
#ifdef X5_ET580_SERVICE
#include "notify.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <linux/bsg.h>
#include <scsi/sg.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define UFS_RPMB_WLUN 49476u
#define RPMB_SECURITY_PROTOCOL 0xec
#define SECURITY_PROTOCOL_IN 0xa2
#define SECURITY_PROTOCOL_OUT 0xb5
#define RPMB_REGION_ZERO 1
#define RPMB_TIMEOUT_MS 3000
/* Use the page-rounded registration size accepted by Sony's legacy QSEE. */
#define QSEECOM_RPMB_BUFFER_SIZE (20u * 1024u)

static volatile sig_atomic_t stop;
static int bsg_fd;
static bool serving;
static struct x5_rpmb_reader reader;
#ifdef X5_COMBINED_LISTENER
static bool authenticated_writes;
#endif

static void request_stop(int signal_number)
{
	(void)signal_number;
	stop = 1;
}

static int open_rpmb_wlun(const char *name)
{
	unsigned int host, channel, target, lun, dev_major, dev_minor;
	char path[128], canonical[64], driver[32];
	struct stat info;
	FILE *attribute;
	int fd;

	if (strlen(name) >= sizeof(canonical) ||
	    sscanf(name, "%9u:%9u:%9u:%9u", &host, &channel, &target, &lun) != 4)
		return -EINVAL;
	snprintf(canonical, sizeof(canonical), "%u:%u:%u:%u",
		 host, channel, target, lun);
	if (strcmp(name, canonical) || channel || target || lun != UFS_RPMB_WLUN)
		return -EINVAL;

	snprintf(path, sizeof(path), "/sys/class/scsi_host/host%u/proc_name", host);
	attribute = fopen(path, "re");
	if (!attribute)
		return -errno;
	int fields = fscanf(attribute, "%31s", driver);
	fclose(attribute);
	if (fields != 1 || strcmp(driver, "ufshcd"))
		return -ENODEV;

	snprintf(path, sizeof(path), "/dev/bsg/%s", canonical);
	fd = open(path, O_RDWR | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return -errno;
	if (fstat(fd, &info) || !S_ISCHR(info.st_mode))
		goto invalid;

	snprintf(path, sizeof(path), "/sys/class/bsg/%s/dev", canonical);
	attribute = fopen(path, "re");
	if (!attribute)
		goto invalid;
	fields = fscanf(attribute, "%u:%u", &dev_major, &dev_minor);
	fclose(attribute);
	if (fields != 2 || dev_major != major(info.st_rdev) ||
	    dev_minor != minor(info.st_rdev))
		goto invalid;

	if (flock(fd, LOCK_EX | LOCK_NB)) {
		int status = -errno;

		close(fd);
		return status;
	}
	return fd;

invalid:
	close(fd);
	return -ENODEV;
}

static int security_transfer(int fd, int incoming, uint8_t *bytes, uint32_t size)
{
	uint8_t cdb[12] = {
		incoming ? SECURITY_PROTOCOL_IN : SECURITY_PROTOCOL_OUT,
		RPMB_SECURITY_PROTOCOL, 0, RPMB_REGION_ZERO, 0, 0,
		(uint8_t)(size >> 24), (uint8_t)(size >> 16),
		(uint8_t)(size >> 8), (uint8_t)size,
	};
	uint8_t sense[32];
	struct sg_io_v4 io = {
		.guard = 'Q',
		.protocol = BSG_PROTOCOL_SCSI,
		.subprotocol = BSG_SUB_PROTOCOL_SCSI_CMD,
		.request_len = sizeof(cdb),
		.request = (uintptr_t)cdb,
		.max_response_len = sizeof(sense),
		.response = (uintptr_t)sense,
		.timeout = RPMB_TIMEOUT_MS,
	};

	if (incoming) {
		io.din_xfer_len = size;
		io.din_xferp = (uintptr_t)bytes;
	} else {
		io.dout_xfer_len = size;
		io.dout_xferp = (uintptr_t)bytes;
	}
	if (ioctl(fd, SG_IO, &io) < 0)
		return -errno;
	if (io.device_status || io.transport_status || io.driver_status ||
	    io.din_resid || io.dout_resid)
		return -EIO;
	return 0;
}

static int read_frames(void *context, const uint8_t *request, uint8_t *response,
		       size_t count)
{
	const int fd = *(const int *)context;
	uint8_t frame[X5_RPMB_FRAME_SIZE];
	int status;

	if (!count || count > reader.frames_per_transfer || request[510] ||
	    (request[511] != 4 && !(request[511] == 2 && count == 1)))
		return -EINVAL;

	memcpy(frame, request, sizeof(frame));
	status = security_transfer(fd, 0, frame, sizeof(frame));
	if (!status)
		status = security_transfer(fd, 1, response, (uint32_t)count * sizeof(frame));
	if (serving
#ifdef X5_ET580_SERVICE
	    && status
#endif
	   )
		fprintf(stderr, "event=rpmb_read kind=%s frames=%zu transport=%d\n",
			request[511] == 2 ? "counter" : "data", count, status);
	return status;
}

#ifdef X5_COMBINED_LISTENER
static int write_frames(void *context, uint8_t *request, uint8_t *response,
			size_t count)
{
	const int fd = *(const int *)context;
	uint8_t result_request[X5_RPMB_FRAME_SIZE] = { [511] = 5 };
	int status;

	status = security_transfer(fd, 0, request,
				   (uint32_t)count * X5_RPMB_FRAME_SIZE);
	if (!status)
		status = security_transfer(fd, 0, result_request, sizeof(result_request));
	if (!status)
		status = security_transfer(fd, 1, response, X5_RPMB_FRAME_SIZE);
	return status;
}
#endif

static int dispatch(struct qs_store *store, void *buffer, size_t size)
{
	int status;

	(void)store;
#ifdef X5_COMBINED_LISTENER
	if (authenticated_writes) {
		const struct x5_rpmb_writer writer = {
			.reader = &reader,
			.write_frames = write_frames,
		};

		status = x5_rpmb_authenticated_dispatch(&writer, buffer, size);
	} else
#endif
		status = x5_rpmb_read_only_dispatch(&reader, buffer, size);
	if (size >= 4
#ifdef X5_ET580_SERVICE
	    && status
#endif
	   ) {
		const uint8_t *header = buffer;
		/* Only the envelope command ID is logged, never frame contents. */
		fprintf(stderr, "event=rpmb_dispatch command=%02x%02x%02x%02x status=%d\n",
			header[3], header[2], header[1], header[0], status);
	}
	return status;
}

static int check_counter(void)
{
	enum { NONCE = 484, NONCE_SIZE = 16, COUNTER = 500 };
	uint8_t request[X5_RPMB_FRAME_SIZE] = {[511] = 2};
	uint8_t reply[X5_RPMB_FRAME_SIZE];
	uint8_t first_count[4];

	for (size_t i = 0; i < 2; i++) {
		if (getrandom(request + NONCE, NONCE_SIZE, 0) != NONCE_SIZE)
			return -EIO;
		int status = read_frames(&bsg_fd, request, reply, 1);

		if (status)
			return status;
		if (reply[508] || reply[509] || reply[510] != 2 || reply[511] ||
		    memcmp(request + NONCE, reply + NONCE, NONCE_SIZE))
			return -EBADMSG;
		if (i && memcmp(first_count, reply + COUNTER, sizeof(first_count)))
			return -EBADMSG;
		memcpy(first_count, reply + COUNTER, sizeof(first_count));
	}
	puts("Two RPMB counter replies match their nonces and report the same count");
	return 0;
}

static uint32_t parse_number(const char *input, uint32_t max)
{
	if (input[0] < '0' || input[0] > '9')
		return 0;
	char *end;
	errno = 0;
	unsigned long number = strtoul(input, &end, 10);

	return errno || *end || number > max ? 0 : (uint32_t)number;
}

#ifdef X5_COMBINED_LISTENER
#ifdef X5_ET580_SERVICE
static void notify_ready(void *data)
{
	(void)data;
	if (qs_notify("READY=1\nSTATUS=QSEE listeners registered") < 0)
		perror("QSEE listener readiness notification");
}

static bool et580_private_store(int fd, const char *path)
{
	struct stat info;

	return authenticated_writes &&
	       !strcmp(path, "/var/lib/xperia5-fingerprint/tee") &&
	       !fstat(fd, &info) && info.st_uid == 0 && (info.st_mode & 0777) == 0700;
}
#endif

static int serve_combined(const struct qs_service *rpmb_service, const char *path)
{
	struct qs_store store = { .root_fd = -1 };
	struct statvfs fs;
	struct qs_service *services;
	int status, saved_errno;

	if (qs_store_open(&store, path, 0600, 0700))
		return -1;
	if (fstatvfs(store.root_fd, &fs)) {
		status = -1;
		goto close_store;
	}
	if (!(fs.f_flag & ST_RDONLY)
#ifdef X5_ET580_ENROLLMENT_TRIAL
	    && !authenticated_writes
#endif
#ifdef X5_ET580_SERVICE
	    && !et580_private_store(store.root_fd, path)
#endif
	   ) {
		errno = EROFS;
		status = -1;
		goto close_store;
	}
	services = calloc(qs_builtin_service_count + 1, sizeof(*services));
	if (!services) {
		status = -1;
		goto close_store;
	}
	memcpy(services, qs_builtin_services,
	       qs_builtin_service_count * sizeof(*services));
	services[qs_builtin_service_count] = *rpmb_service;
	status = qs_qseecom_transport.serve(&store, services,
					  qs_builtin_service_count + 1,
					  &stop,
#ifdef X5_ET580_SERVICE
					  notify_ready,
#else
					  NULL,
#endif
					  NULL);
	free(services);

close_store:
	saved_errno = errno;
	qs_store_close(&store);
	errno = saved_errno;
	return status;
}
#endif

int main(int argc, char **argv)
{
	const struct qs_service service = {
		.id = X5_RPMB_LISTENER_ID,
		.buffer_size = QSEECOM_RPMB_BUFFER_SIZE,
		.dispatch = dispatch,
	};
	const struct sigaction signals = {.sa_handler = request_stop};
	int counter_check = argc == 5 && !strcmp(argv[4], "--check-counter");
	bool combined = false;
	int status;

#ifdef X5_COMBINED_LISTENER
	authenticated_writes = argc == 7 && !strcmp(argv[6], "--authenticated-writes");
	combined = (argc == 6 || authenticated_writes) && !strcmp(argv[4], "--state-dir");
#endif
	if (argc != 4 && !counter_check && !combined) {
		fprintf(stderr, "usage: %s SCSI_ADDRESS SECTORS_512 FRAMES_PER_TRANSFER [--check-counter]\n",
			argv[0]);
#ifdef X5_COMBINED_LISTENER
		fputs("Use --state-dir DIRECTORY to also serve FS and GPFS from a read-only mount.\n",
		      stderr);
		fputs("Append --authenticated-writes to relay signed RPMB writes from the TEE.\n",
		      stderr);
#endif
		return 2;
	}
	reader.sectors = parse_number(argv[2], UINT32_MAX);
	reader.frames_per_transfer = parse_number(argv[3], 39);
	if (!reader.sectors || !reader.frames_per_transfer)
		return 2;
	bsg_fd = open_rpmb_wlun(argv[1]);
	if (bsg_fd < 0) {
		fprintf(stderr, "RPMB W-LUN: %s\n", strerror(-bsg_fd));
		return 1;
	}
	reader.read_frames = read_frames;
	reader.context = &bsg_fd;

	if (counter_check) {
		status = check_counter();
		if (status)
			fprintf(stderr, "RPMB counter: %s\n", strerror(-status));
		close(bsg_fd);
		return status ? 1 : 0;
	}

	if (sigaction(SIGINT, &signals, NULL) || sigaction(SIGTERM, &signals, NULL)) {
		perror("sigaction");
		close(bsg_fd);
		return 1;
	}
	serving = true;
#ifdef X5_COMBINED_LISTENER
	if (combined)
		status = serve_combined(&service, argv[5]);
	else
		status = qs_qseecom_transport.serve(NULL, &service, 1, &stop, NULL, NULL);
#else
	status = qs_qseecom_transport.serve(NULL, &service, 1, &stop, NULL, NULL);
#endif
	if (status)
		perror("QSEECOM RPMB listener");
	close(bsg_fd);
	return status ? 1 : 0;
}
