// Fuzzes how scrollmsg consumes an IPC reply from the compositor: ipc_recv_response() over a socket,
// the JSON parse, success() and pretty_print() for each request type scrollmsg can send.
// The input is the reply payload; its first byte picks the request type. The 14-byte IPC header is
// framed by the harness the way the server frames every reply (magic, exact payload length, type).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define main scrollmsg_main
#include "../swaymsg/main.c"
#undef main

// IPC wire header (common/ipc-client.c keeps these private): "i3-ipc", u32 length, u32 type
static const char ipc_magic[] = {'i', '3', '-', 'i', 'p', 'c'};
#define IPC_HEADER_SIZE (sizeof(ipc_magic) + 8)

static const uint32_t types[] = {
	IPC_COMMAND, IPC_GET_WORKSPACES, IPC_GET_OUTPUTS, IPC_GET_TREE, IPC_GET_MARKS,
	IPC_GET_BAR_CONFIG, IPC_GET_VERSION, IPC_GET_BINDING_MODES, IPC_GET_CONFIG,
	IPC_GET_BINDING_STATE, IPC_GET_INPUTS, IPC_GET_SEATS, IPC_GET_SCROLLER,
	IPC_GET_TRAILS, IPC_GET_SPACES, IPC_GET_BINDINGS, IPC_GET_LAYER_SURFACES,
	IPC_SUBSCRIBE,
};

int LLVMFuzzerInitialize(int *argc, char ***argv) {
	sway_log_init(SWAY_SILENT, NULL);
	// pretty_print writes to stdout; keep the fuzzer log readable
	static char sink[4096];
	stdout = fmemopen(sink, sizeof(sink), "w");
	if (!stdout) {
		return 1;
	}
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size < 1 || size > 60000) {
		return -1;
	}
	uint32_t type = types[data[0] % (sizeof(types) / sizeof(types[0]))];
	const uint8_t *payload = data + 1;
	uint32_t len = size - 1;

	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
		return -1;
	}
	char header[IPC_HEADER_SIZE];
	memcpy(header, ipc_magic, sizeof(ipc_magic));
	memcpy(header + sizeof(ipc_magic), &len, sizeof(len));
	memcpy(header + sizeof(ipc_magic) + sizeof(len), &type, sizeof(type));
	if (write(sv[1], header, sizeof(header)) != (ssize_t)sizeof(header) ||
			(len && write(sv[1], payload, len) != (ssize_t)len)) {
		close(sv[0]);
		close(sv[1]);
		return -1;
	}
	close(sv[1]);

	struct ipc_response *reply = ipc_recv_response(sv[0]);
	close(sv[0]);
	if (!reply) {
		return 0;
	}
	json_tokener *tok = json_tokener_new_ex(JSON_MAX_DEPTH);
	json_object *obj = json_tokener_parse_ex(tok, reply->payload, -1);
	enum json_tokener_error err = json_tokener_get_error(tok);
	json_tokener_free(tok);
	if (obj != NULL && err == json_tokener_success) {
		success(obj, true);
		pretty_print(type, obj);
		json_object_put(obj);
	}
	free_ipc_response(reply);
	return 0;
}
