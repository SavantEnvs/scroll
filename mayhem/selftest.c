// Known-answer functional checks of the code the fuzz targets exercise. Built with the project's NORMAL
// flags by build.sh; mayhem/test.sh runs it and counts the PASS/FAIL lines it prints.
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "list.h"
#include "log.h"
#include "loop.h"
#include "stringop.h"
#include "util.h"
#ifdef SELFTEST_BAR
#include "swaybar/bar.h"
#include "swaybar/i3bar.h"
#include "swaybar/status_line.h"
#endif
#ifdef SELFTEST_NAG
#include "swaynag/config.h"
#include "swaynag/swaynag.h"
#include "swaynag/types.h"
#endif

#define main scrollmsg_main
#include "../swaymsg/main.c"
#undef main

// IPC wire header (common/ipc-client.c keeps these private): "i3-ipc", u32 length, u32 type
static const char ipc_magic[] = {'i', '3', '-', 'i', 'p', 'c'};
#define IPC_HEADER_SIZE (sizeof(ipc_magic) + 8)

static int failed;
static void check(const char *name, int ok) {
	printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		failed++;
	}
}

static void t_stringop(void) {
	int argc = 0;
	char **argv = split_args("bindsym $mod+Return exec \"foo bar\" 'x y'", &argc);
	check("split_args count", argc == 5);
	check("split_args keeps quotes", argc == 5 && strcmp(argv[3], "\"foo bar\"") == 0);
	free_argv(argc, argv);

	char *s = strdup("  \"quoted\"  ");
	strip_whitespace(s);
	check("strip_whitespace", strcmp(s, "\"quoted\"") == 0);
	strip_quotes(s);
	check("strip_quotes", strcmp(s, "quoted") == 0);
	free(s);

	char *str = strdup("one,two three");
	char *cur = str, matched = 0;
	char *a = argsep(&cur, ", ", &matched);
	check("argsep first token", a && strcmp(a, "one") == 0 && matched == ',');
	char *b = argsep(&cur, ", ", &matched);
	check("argsep second token", b && strcmp(b, "two") == 0 && matched == ' ');
	free(str);

	char *u = strdup("a\\tb\\\\c");
	unescape_string(u);
	check("unescape_string", u[0] == 'a');
	free(u);

	list_t *l = split_string("a/b/c", "/");
	check("split_string", l->length == 3 && strcmp(l->items[2], "c") == 0);
	list_free_items_and_destroy(l);
	char *j = join_args((char *[]){"x", "y", "z"}, 3);
	check("join_args", strcmp(j, "x y z") == 0);
	free(j);
	check("parse_color", ({ uint32_t c = 0; parse_color("#112233", &c) && c == 0x112233ff; }));
}

#ifdef SELFTEST_BAR
static void t_status(void) {
	const char *input =
		"{\"version\":1}\n[\n[{\"full_text\":\"hello\",\"name\":\"n1\",\"urgent\":true,"
		"\"color\":\"#ff0000\",\"markup\":\"pango\"},{\"full_text\":\"world\"}],\n";
	int p[2];
	if (pipe(p) != 0) {
		check("status pipe", 0);
		return;
	}
	fcntl(p[0], F_SETFL, O_NONBLOCK);
	struct swaybar bar = {0};
	bar.eventloop = loop_create();
	struct status_line st = {0};
	st.bar = &bar;
	st.buffer_size = 8192;
	st.buffer = malloc(st.buffer_size);
	st.read_fd = p[0];
	int w[2];
	if (pipe(w) != 0) {
		check("status write pipe", 0);
		return;
	}
	st.write_fd = w[1];
	st.read = fdopen(dup(p[0]), "r");
	if (write(p[1], input, strlen(input)) < 0) {
		check("status write", 0);
	}
	status_handle_readable(&st);
	check("status protocol is i3bar", st.protocol == PROTOCOL_I3BAR);
	int n = 0, found = 0;
	struct i3bar_block *blk;
	wl_list_for_each(blk, &st.blocks, link) {
		n++;
		if (blk->full_text && strcmp(blk->full_text, "hello") == 0) {
			found = blk->urgent && blk->markup && blk->color_set && blk->color == 0xff0000ff &&
				strcmp(blk->name, "n1") == 0;
		}
	}
	check("status block count", n == 2);
	check("status block fields", found);
}

#endif
#ifdef SELFTEST_NAG
static void t_nag(void) {
	char path[] = "/tmp/selftest-nag-XXXXXX";
	int fd = mkstemp(path);
	const char *cfg = "# comment\nbackground=112233\n[mytype]\nmessage=hi\nbutton-padding=7\n";
	if (write(fd, cfg, strlen(cfg)) < 0) {
		check("nag write", 0);
	}
	close(fd);
	struct swaynag nag = {0};
	list_t *types = create_list();
	swaynag_types_add_default(types);
	nag.buttons = create_list();
	wl_list_init(&nag.outputs);
	wl_list_init(&nag.seats);
	int r = swaynag_load_config(path, &nag, types);
	unlink(path);
	check("nag config loads", r == 0);
	struct swaynag_type *t = swaynag_type_get(types, "<config>");
	check("nag background color", t && t->background == 0x112233ff);
	struct swaynag_type *m = swaynag_type_get(types, "mytype");
	check("nag section type", m && m->button_padding == 7);
	check("nag message", nag.message && strcmp(nag.message, "hi") == 0);
}

#endif

#ifdef SELFTEST_BAR
static void t_reply(void) {
	int sv[2];
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	const char *payload = "[{\"success\":true}]";
	uint32_t len = strlen(payload), type = IPC_COMMAND;
	char header[IPC_HEADER_SIZE];
	memcpy(header, ipc_magic, sizeof(ipc_magic));
	memcpy(header + sizeof(ipc_magic), &len, 4);
	memcpy(header + sizeof(ipc_magic) + 4, &type, 4);
	if (write(sv[1], header, sizeof(header)) < 0 || write(sv[1], payload, len) < 0) {
		check("reply write", 0);
	}
	struct ipc_response *r = ipc_recv_response(sv[0]);
	check("ipc reply size", r && r->size == len && r->type == IPC_COMMAND);
	check("ipc reply payload", r && strcmp(r->payload, payload) == 0);
	json_object *o = json_tokener_parse("{\"success\":false,\"parse_error\":false}");
	check("success() false", !success_object(o));
	json_object_put(o);
	o = json_tokener_parse("{\"success\":true}");
	check("success() true", success_object(o));
	json_object_put(o);
}

#endif

int main(void) {
	sway_log_init(SWAY_SILENT, NULL);
#ifdef SELFTEST_BAR
	t_stringop();
	t_status();
	t_reply();
#endif
#ifdef SELFTEST_NAG
	t_nag();
#endif
	printf("DONE failed=%d\n", failed);
	return failed ? 1 : 0;
}
