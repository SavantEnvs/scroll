// Fuzzes the shared argument/string tokenizers used by every scroll command, config and IPC path
// (common/stringop.c). First byte selects the function, the rest is the string.
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "list.h"
#include "stringop.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size < 1) {
		return -1;
	}
	uint8_t mode = data[0] % 7;
	char *str = malloc(size);
	memcpy(str, data + 1, size - 1);
	str[size - 1] = '\0';

	switch (mode) {
	case 0: {
		int argc = 0;
		char **argv = split_args(str, &argc);
		if (argv) {
			// join_args asserts argc > 0 (common/stringop.c: "argc should be positive")
			if (argc > 0) {
				char *joined = join_args(argv, argc);
				free(joined);
			}
			free_argv(argc, argv);
		}
		break;
	}
	case 1: {
		char *cur = str;
		char matched = 0;
		char *tok;
		while ((tok = argsep(&cur, ",; \t", &matched)) != NULL) {
			if (cur == NULL) {
				break;
			}
		}
		break;
	}
	case 2:
		strip_quotes(str);
		break;
	case 3:
		strip_whitespace(str);
		break;
	case 4:
		unescape_string(str);
		break;
	case 5: {
		list_t *l = split_string(str, " ,;/");
		list_free_items_and_destroy(l);
		break;
	}
	case 6: {
		char *a = lenient_strcat(NULL, str);
		(void)a;
		has_prefix(str, "bind");
		char *f = format_str("%s", str);
		free(f);
		break;
	}
	}
	free(str);
	return 0;
}
