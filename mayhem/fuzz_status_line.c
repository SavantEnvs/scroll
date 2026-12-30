// Fuzzes the swaybar status_command reader: protocol detection (i3bar JSON header vs plain text) and the
// i3bar JSON block stream, via the same entry point swaybar's event loop calls on a readable fd.
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "log.h"
#include "loop.h"
#include "swaybar/bar.h"
#include "swaybar/i3bar.h"
#include "swaybar/status_line.h"

static struct loop *eventloop;

int LLVMFuzzerInitialize(int *argc, char ***argv) {
	sway_log_init(SWAY_SILENT, NULL);
	eventloop = loop_create();
	return 0;
}

static void feed(int fd, const uint8_t *data, size_t size) {
	while (size > 0) {
		ssize_t n = write(fd, data, size);
		if (n <= 0) {
			break;
		}
		data += n;
		size -= n;
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	// the pipe is the status_command's stdout; one pipe buffer (64K) is the most a single wakeup reads
	if (size > 65000) {
		return -1;
	}
	int p[2];
	if (pipe(p) != 0) {
		return -1;
	}
	// swaybar sets O_NONBLOCK on the read end (status_line_init)
	fcntl(p[0], F_SETFL, O_NONBLOCK);
	int w[2]; // the status command's stdin (click events go here)
	if (pipe(w) != 0) {
		close(p[0]);
		close(p[1]);
		return -1;
	}
	fcntl(w[1], F_SETFL, O_NONBLOCK);
	int wr = w[1];

	struct swaybar bar = {0};
	bar.eventloop = eventloop;
	struct status_line status = {0};
	status.bar = &bar;
	status.stop_signal = 19;
	status.cont_signal = 18;
	status.buffer_size = 8192;
	status.buffer = malloc(status.buffer_size);
	status.read_fd = p[0];
	status.write_fd = wr;
	status.read = fdopen(dup(p[0]), "r");

	// the writer end stays open (as a live status command would), so reads end in EAGAIN
	size_t half = size / 2;
	// status_in() calls status_handle_readable only when the fd has data (EOF arrives as POLLHUP and
	// goes to status_error instead), so a chunk is only delivered when it is non-empty.
	if (half > 0) {
		feed(p[1], data, half);
		status_handle_readable(&status);
	}
	if (size - half > 0 && status.protocol != PROTOCOL_ERROR) {
		feed(p[1], data + half, size - half);
		status_handle_readable(&status);
	}

	if (status.tokener) { // set once the i3bar header was accepted, whatever the protocol became after
		struct i3bar_block *block, *tmp;
		wl_list_for_each_safe(block, tmp, &status.blocks, link) {
			wl_list_remove(&block->link);
			i3bar_block_unref(block);
		}
		json_tokener_free(status.tokener);
	}
	if (status.read_fd != -1) {
		close(status.read_fd);
	}
	if (status.write_fd != -1) {
		close(status.write_fd);
	}
	fclose(status.read);
	close(w[0]);
	close(p[1]);
	free(status.buffer);
	return 0;
}
