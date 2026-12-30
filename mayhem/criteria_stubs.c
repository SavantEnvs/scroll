// Stand-ins for the compositor state sway/criteria.c matches against (views, seats, the node tree). They
// are only reachable from the matching functions (criteria_matches_*, criteria_get_containers), never from
// criteria_parse / criteria_duplicate / criteria_is_equal / criteria_destroy, which the harness drives.
#include <stdbool.h>
#include <stddef.h>
#include "sway/config.h"
#include "sway/input/input-manager.h"
#include "sway/input/seat.h"
#include "sway/tree/container.h"
#include "sway/tree/node.h"
#include "sway/tree/root.h"
#include "sway/tree/view.h"

struct sway_config *config = NULL;

bool container_is_floating_or_child(struct sway_container *container) { return false; }
struct sway_seat *input_manager_current_seat(void) { return NULL; }
struct sway_node *node_by_id(size_t id) { return NULL; }
void root_for_each_container(void (*f)(struct sway_container *con, void *data), void *data) {}
struct sway_container *seat_get_focused_container(struct sway_seat *seat) { return NULL; }
const char *view_get_title(struct sway_view *view) { return NULL; }
const char *view_get_app_id(struct sway_view *view) { return NULL; }
const char *view_get_sandbox_engine(struct sway_view *view) { return NULL; }
const char *view_get_sandbox_app_id(struct sway_view *view) { return NULL; }
const char *view_get_sandbox_instance_id(struct sway_view *view) { return NULL; }
const char *view_get_tag(struct sway_view *view) { return NULL; }
const char *view_get_shell(struct sway_view *view) { return NULL; }
bool view_is_urgent(struct sway_view *view) { return false; }
