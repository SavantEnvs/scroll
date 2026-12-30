// Fuzzes scrollnag's config file reader (swaynag_load_config -> swaynag_parse_options per line).
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "list.h"
#include "log.h"
#include "swaynag/config.h"
#include "swaynag/swaynag.h"
#include "swaynag/types.h"

int LLVMFuzzerInitialize(int *argc, char ***argv) {
	// config lines can ask for --detailed-message (reads stdin) or print usage: keep both inert
	// (the config reader reports problems with fprintf(stderr); only that FILE* is swapped, the
	// sanitizer and libFuzzer reports still reach fd 2)
	static char out_sink[4096], err_sink[4096];
	stdin = fmemopen((void *)"", 1, "r");
	stdout = fmemopen(out_sink, sizeof(out_sink), "w");
	stderr = fmemopen(err_sink, sizeof(err_sink), "w");
	if (!stdin || !stdout || !stderr) {
		return 1;
	}
	sway_log_init(SWAY_SILENT, NULL);
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	const char *tmpdir = getenv("TMPDIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/scrollnag-config-XXXXXX", tmpdir ? tmpdir : "/tmp");
	int fd = mkstemp(path);
	if (fd < 0) {
		return -1;
	}
	size_t off = 0;
	while (off < size) {
		ssize_t n = write(fd, data + off, size - off);
		if (n <= 0) {
			break;
		}
		off += n;
	}
	close(fd);

	// same state scrollnag's main() builds before loading the config
	struct swaynag swaynag = {0};
	list_t *types = create_list();
	swaynag_types_add_default(types);
	swaynag.buttons = create_list();
	wl_list_init(&swaynag.outputs);
	wl_list_init(&swaynag.seats);
	struct swaynag_button *button_close = calloc(1, sizeof(struct swaynag_button));
	button_close->text = strdup("X");
	button_close->type = SWAYNAG_ACTION_DISMISS;
	list_add(swaynag.buttons, button_close);
	swaynag.details.details_text = strdup("Toggle details");

	swaynag_load_config(path, &swaynag, types);
	unlink(path);
	// a `type=` line makes swaynag.type point into the list; main() replaces it with a merged clone
	// and never frees the list entry through it, so drop the alias before destroying both
	swaynag.type = NULL;

	swaynag_types_free(types);
	swaynag_destroy(&swaynag);
	return 0;
}
