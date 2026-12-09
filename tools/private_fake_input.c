/*
 * Test-only pointer injector for Adaptive Cursor's isolated nested KWin.
 *
 * This deliberately refuses normal Wayland socket names and normal runtime
 * directories. It is not a general input-injection utility and must never be
 * used against the live desktop session.
 *
 * SPDX-License-Identifier: MIT
 */
#define _POSIX_C_SOURCE 200809L

#include "fake-input-client-protocol.h"

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>

struct client_state {
    struct org_kde_kwin_fake_input *fake_input;
    uint32_t version;
};

static volatile sig_atomic_t running = 1;

static void stop_running(int signal_number)
{
    (void)signal_number;
    running = 0;
}

static void registry_global(void *data,
                            struct wl_registry *registry,
                            uint32_t name,
                            const char *interface,
                            uint32_t version)
{
    struct client_state *state = data;

    if (strcmp(interface, org_kde_kwin_fake_input_interface.name) != 0) {
        return;
    }

    state->version = version < 6 ? version : 6;
    state->fake_input = wl_registry_bind(registry,
                                         name,
                                         &org_kde_kwin_fake_input_interface,
                                         state->version);
}

static void registry_global_remove(void *data,
                                   struct wl_registry *registry,
                                   uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

static bool starts_with(const char *text, const char *prefix)
{
    return text && prefix && strncmp(text, prefix, strlen(prefix)) == 0;
}

static bool parse_double(const char *text, double *value)
{
    char *end = NULL;
    errno = 0;
    const double parsed = strtod(text, &end);
    if (errno != 0 || !end || *end != '\0') {
        return false;
    }
    *value = parsed;
    return true;
}

static bool parse_unsigned(const char *text, unsigned *value)
{
    char *end = NULL;
    errno = 0;
    const unsigned long parsed = strtoul(text, &end, 10);
    if (errno != 0 || !end || *end != '\0' || parsed > 3600000UL) {
        return false;
    }
    *value = (unsigned)parsed;
    return true;
}

static void sleep_milliseconds(unsigned milliseconds)
{
    struct timespec requested = {
        .tv_sec = (time_t)(milliseconds / 1000U),
        .tv_nsec = (long)(milliseconds % 1000U) * 1000000L,
    };

    while (running && nanosleep(&requested, &requested) < 0 && errno == EINTR) {
    }
}

static void usage(const char *program)
{
    fprintf(stderr,
            "usage: %s --socket adaptivecursor-private-N --x X --y Y "
            "[--hold-ms N] [--repeat-ms N]\n",
            program);
}

static void destroy_fake_input(struct client_state *state)
{
    if (!state->fake_input) {
        return;
    }
    if (state->version >= ORG_KDE_KWIN_FAKE_INPUT_DESTROY_SINCE_VERSION) {
        org_kde_kwin_fake_input_destroy(state->fake_input);
    } else {
        wl_proxy_destroy((struct wl_proxy *)state->fake_input);
    }
    state->fake_input = NULL;
}

int main(int argc, char **argv)
{
    const char *socket_name = NULL;
    double x = 640.0;
    double y = 400.0;
    unsigned hold_ms = 0;
    unsigned repeat_ms = 50;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            socket_name = argv[++i];
        } else if (strcmp(argv[i], "--x") == 0 && i + 1 < argc) {
            if (!parse_double(argv[++i], &x)) {
                usage(argv[0]);
                return 2;
            }
        } else if (strcmp(argv[i], "--y") == 0 && i + 1 < argc) {
            if (!parse_double(argv[++i], &y)) {
                usage(argv[0]);
                return 2;
            }
        } else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) {
            if (!parse_unsigned(argv[++i], &hold_ms)) {
                usage(argv[0]);
                return 2;
            }
        } else if (strcmp(argv[i], "--repeat-ms") == 0 && i + 1 < argc) {
            if (!parse_unsigned(argv[++i], &repeat_ms) || repeat_ms == 0) {
                usage(argv[0]);
                return 2;
            }
        } else {
            usage(argv[0]);
            return 2;
        }
    }

    const char *enabled = getenv("ADAPTIVECURSOR_PRIVATE_TEST");
    const char *runtime_dir = getenv("XDG_RUNTIME_DIR");
    const char *display_name = getenv("WAYLAND_DISPLAY");
    if (!enabled || strcmp(enabled, "1") != 0
        || !starts_with(runtime_dir, "/tmp/adaptivecursor-smoke.")
        || strstr(runtime_dir, "..") != NULL
        || !starts_with(socket_name, "adaptivecursor-private-")
        || !display_name || strcmp(display_name, socket_name) != 0
        || strchr(socket_name, '/')) {
        fprintf(stderr,
                "refusing input injection: an isolated Adaptive Cursor test "
                "runtime and private socket are mandatory\n");
        return 2;
    }

    signal(SIGINT, stop_running);
    signal(SIGTERM, stop_running);

    struct wl_display *display = wl_display_connect(socket_name);
    if (!display) {
        fprintf(stderr, "failed to connect to private Wayland socket %s\n", socket_name);
        return 1;
    }

    struct client_state state = {0};
    struct wl_registry *registry = wl_display_get_registry(display);
    if (!registry) {
        fprintf(stderr, "failed to obtain Wayland registry\n");
        wl_display_disconnect(display);
        return 1;
    }
    wl_registry_add_listener(registry, &registry_listener, &state);
    if (wl_display_roundtrip(display) < 0 || !state.fake_input || state.version < 3) {
        fprintf(stderr,
                "private compositor lacks org_kde_kwin_fake_input v3+ "
                "(advertised version %u)\n",
                state.version);
        destroy_fake_input(&state);
        wl_registry_destroy(registry);
        wl_display_disconnect(display);
        return 1;
    }

    org_kde_kwin_fake_input_authenticate(
        state.fake_input,
        "Adaptive Cursor private nested test",
        "Deterministic pointer motion on an isolated test-only Wayland socket");
    if (wl_display_roundtrip(display) < 0) {
        fprintf(stderr, "private fake-input authentication roundtrip failed\n");
        destroy_fake_input(&state);
        wl_registry_destroy(registry);
        wl_display_disconnect(display);
        return 1;
    }

    fprintf(stdout,
            "private fake input ready socket=%s protocol=%u position=%.3f,%.3f\n",
            socket_name,
            state.version,
            x,
            y);
    fflush(stdout);

    unsigned elapsed = 0;
    while (running && (hold_ms == 0 || elapsed < hold_ms)) {
        org_kde_kwin_fake_input_pointer_motion_absolute(
            state.fake_input, wl_fixed_from_double(x), wl_fixed_from_double(y));
        if (wl_display_flush(display) < 0 && errno != EAGAIN) {
            fprintf(stderr, "private fake-input flush failed\n");
            break;
        }
        const unsigned interval = hold_ms != 0 && hold_ms - elapsed < repeat_ms
            ? hold_ms - elapsed
            : repeat_ms;
        if (interval == 0) {
            break;
        }
        sleep_milliseconds(interval);
        elapsed += interval;
    }

    destroy_fake_input(&state);
    wl_registry_destroy(registry);
    wl_display_flush(display);
    wl_display_disconnect(display);
    return 0;
}
