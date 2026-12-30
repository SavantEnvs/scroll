// Fuzzes scroll's window-criteria parser, the `[app_id="x" title=...]` prefix of every `for_window`,
// `assign` and `[criteria] command` line from the config file and from IPC `scrollmsg` commands.
// criteria_parse() is the compositor's own entry point (sway/commands.c and sway/commands/*.c call it
// with the raw command text); the compositor state the matchers read is stubbed (mayhem/criteria_stubs.c).
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sway/criteria.h"
#include "log.h"

int LLVMFuzzerInitialize(int *argc, char ***argv) {
	sway_log_init(SWAY_SILENT, NULL);
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size > 4096) {
		return -1;
	}
	// criteria_parse takes a NUL-terminated, writable C string, as every caller passes one
	char *raw = malloc(size + 1);
	memcpy(raw, data, size);
	raw[size] = '\0';

	char *error = NULL;
	struct criteria *criteria = criteria_parse(raw, &error);
	if (criteria) {
		struct criteria *copy = criteria_duplicate(criteria);
		criteria_is_equal(criteria, copy);
		criteria_is_empty(criteria);
		criteria_destroy(copy);
		criteria_destroy(criteria);
	}
	free(error);
	free(raw);
	return 0;
}
