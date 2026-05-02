#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include "json.h"

#define PROGNAME "archbox"

static char distros_path[PATH_MAX];
static char state_dir[PATH_MAX];
static char state_path[PATH_MAX];

static json_value *distros = NULL;
static json_value *state = NULL;

/* ─── Helpers ─────────────────────────────────────────────────────────────── */

static void die(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "error: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(1);
}

static int file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void init_paths(void) {
    /* Find distros.json: check next to executable, then shared data dirs */
    const char *search_paths[] = {
        NULL, /* placeholder for exe-dir */
        "/usr/local/share/archbox/distros.json",
        "/usr/share/archbox/distros.json",
        NULL
    };

    /* Build exe-dir path */
    char exe_dir[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exe_dir, sizeof(exe_dir) - 1);
    if (len != -1) {
        exe_dir[len] = '\0';
        char *slash = strrchr(exe_dir, '/');
        if (slash) {
            *slash = '\0';
            static char exe_path[PATH_MAX];
            snprintf(exe_path, sizeof(exe_path), "%s/distros.json", exe_dir);
            search_paths[0] = exe_path;
        }
    }

    int found = 0;
    for (int i = 0; search_paths[i]; i++) {
        if (file_exists(search_paths[i])) {
            strncpy(distros_path, search_paths[i], sizeof(distros_path) - 1);
            found = 1;
            break;
        }
    }
    if (!found) die("cannot find distros.json (checked next to executable and /usr/local/share/archbox)");

    /* State directory */
    const char *home = getenv("HOME");
    if (!home) die("HOME not set");
    snprintf(state_dir, sizeof(state_dir), "%s/.local/share/archbox", home);
    snprintf(state_path, sizeof(state_path), "%s/containers.json", state_dir);

    /* Create state dir if needed */
    mkdir(state_dir, 0755);
}

static void load_distros(void) {
    char *text = json_read_file(distros_path);
    if (!text) die("cannot read %s", distros_path);
    distros = json_parse(text);
    free(text);
    if (!distros || distros->type != JSON_OBJECT)
        die("invalid distros.json");
}

static void load_state(void) {
    char *text = json_read_file(state_path);
    if (!text) {
        state = json_new_object();
        return;
    }
    state = json_parse(text);
    free(text);
    if (!state) state = json_new_object();
}

static void save_state(void) {
    char *printed = json_print(state);
    if (json_write_file(state_path, printed) != 0)
        die("cannot write state to %s", state_path);
    free(printed);
}


static int run_cmd(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char cmd[4096];
    vsnprintf(cmd, sizeof(cmd), fmt, ap);
    va_end(ap);
    return system(cmd);
}

static int run_cmd_capture(char *buf, size_t bufsz, const char *fmt, ...) {
    char cmd[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(cmd, sizeof(cmd), fmt, ap);
    va_end(ap);
    FILE *p = popen(cmd, "r");
    if (!p) return -1;
    buf[0] = '\0';
    if (fgets(buf, bufsz, p) == NULL) buf[0] = '\0';
    /* strip trailing newline */
    size_t len = strlen(buf);
    while (len > 0 && (buf[len-1] == '\n' || buf[len-1] == '\r'))
        buf[--len] = '\0';
    return pclose(p);
}

/* ─── Help ────────────────────────────────────────────────────────────────── */

static void cmd_help(void) {
    printf(
        PROGNAME " - Install and run distro/arch Docker containers\n"
        "\n"
        "USAGE\n"
        "  " PROGNAME " install | i <distro> <architecture> <version> <prefix> [--restart-unless-stopped]\n"
        "  " PROGNAME " run     | r <prefix>\n"
        "  " PROGNAME " sync    <prefix> <filepath>    # copy file to container's /shared\n"
        "  " PROGNAME " getsync <prefix> <filename> <directory>  # copy specific file from container\n"
        "  " PROGNAME " list    | l\n"
        "  " PROGNAME " remove  | rm <prefix>\n"
        "  " PROGNAME " help    | h | --help\n"
        "\n"
        "EXAMPLES\n"
        "  " PROGNAME " install ubuntu amd64 noble my-ubuntu\n"
        "  " PROGNAME " install debian riscv64 trixie my-riscv --restart-unless-stopped\n"
        "  " PROGNAME " i debian arm64 bookworm my-deb-arm\n"
        "  " PROGNAME " run my-ubuntu\n"
        "  " PROGNAME " r my-deb-arm\n"
        "  " PROGNAME " sync my-ubuntu ./file.txt        # push file.txt to container's /shared\n"
        "  " PROGNAME " getsync my-ubuntu output.txt ./downloads  # pull output.txt from container\n"
        "  " PROGNAME " list\n"
        "\n"
        "FILE TRANSFER\n"
        "  sync    - Copies a file from the host to the container's /shared directory.\n"
        "           The container will be started automatically if needed.\n"
        "           Example: 'archbox sync mycontainer ./myfile.txt' copies myfile.txt\n"
        "           to /shared/myfile.txt inside the container.\n"
        "\n"
        "  getsync - Copies a specific file from the container's /shared directory to a host directory.\n"
        "           The container will be started automatically if needed.\n"
        "           Example: 'archbox getsync mycontainer output.txt ./downloads' copies output.txt\n"
        "           from /shared in the container to the ./downloads directory.\n"
        "\n"
        "AVAILABLE DISTROS AND ARCHITECTURES\n"
    );

    /* Print distro tree from JSON */
    for (int i = 0; i < distros->object.count; i++) {
        const char *dname = distros->object.keys[i];
        json_value *distro = distros->object.vals[i];

        json_value *versions = json_object_get(distro, "versions");

        /* Print each version with its own arch list */
        if (versions && versions->type == JSON_OBJECT) {
            for (int j = 0; j < versions->object.count; j++) {
                const char *ver = versions->object.keys[j];
                json_value *ver_obj = versions->object.vals[j];
                json_value *ver_archs = json_object_get(ver_obj, "architectures");

                /* Build arch list string for this version */
                char arch_str[512] = "";
                if (ver_archs && ver_archs->type == JSON_ARRAY) {
                    for (int k = 0; k < ver_archs->array.count; k++) {
                        if (k > 0) strcat(arch_str, ", ");
                        strcat(arch_str, json_string(ver_archs->array.items[k]));
                    }
                }

                printf("  %-14s %-12s %s\n", dname, ver, arch_str);
                dname = ""; /* only print distro name on first version */
            }
        }
    }

    printf(
        "\n"
        "STATE\n"
        "  Installed containers are tracked in %s\n"
        "  Distros catalog is in %s\n",
        state_path, distros_path
    );
}

/* ─── Install ──────────────────────────────────────────────────────────────── */

static void cmd_install(int argc, char **argv) {
    if (argc < 4)
        die("usage: " PROGNAME " install <distro> <architecture> <version> <prefix> [--restart-unless-stopped]");

    /* Check for optional flags */
    int restart = 0;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--restart-unless-stopped") == 0) {
            restart = 1;
        }
    }

    const char *distro_name = argv[0];
    const char *arch = argv[1];
    const char *version = argv[2];
    const char *prefix = argv[3];

    /* Validate distro */
    json_value *distro = json_object_get(distros, distro_name);
    if (!distro)
        die("unknown distro '%s'. Run '" PROGNAME " --help' for available distros.", distro_name);

    /* Validate version */
    json_value *versions = json_object_get(distro, "versions");
    json_value *version_obj = NULL;
    if (versions && versions->type == JSON_OBJECT) {
        version_obj = json_object_get(versions, version);
    }
    if (!version_obj)
        die("unknown version '%s' for distro '%s'. Run '" PROGNAME " --help' for available versions.",
            version, distro_name);

    /* Validate architecture against this version */
    json_value *ver_archs = json_object_get(version_obj, "architectures");
    int found_arch = 0;
    if (ver_archs && ver_archs->type == JSON_ARRAY) {
        for (int i = 0; i < ver_archs->array.count; i++) {
            const char *a = json_string(ver_archs->array.items[i]);
            if (a && strcmp(a, arch) == 0) { found_arch = 1; break; }
        }
    }
    if (!found_arch)
        die("architecture '%s' not available for %s:%s. Run '" PROGNAME " --help' for available architectures.",
            arch, distro_name, version);

    /* Get Docker platform mapping */
    json_value *arch_map = json_object_get(distro, "arch_map");
    const char *docker_arch = NULL;
    if (arch_map && arch_map->type == JSON_OBJECT) {
        json_value *docker_arch_val = json_object_get(arch_map, arch);
        docker_arch = json_string(docker_arch_val);
    }
    if (!docker_arch) docker_arch = arch;

    /* Check prefix not already used */
    if (json_object_get(state, prefix))
        die("prefix '%s' is already in use.", prefix);

    /* Build image reference */
    char image[256];
    snprintf(image, sizeof(image), "%s:%s", distro_name, version);

    char container[256];
    snprintf(container, sizeof(container), "archbox-%s", prefix);

    /* Pull image */
    printf("==> Pulling %s for platform linux/%s ...\n", image, docker_arch);
    int rc = run_cmd("docker pull --platform linux/%s %s", docker_arch, image);
    if (rc != 0)
        die("docker pull failed with exit code %d", rc);

    /* Create container */
    printf("==> Creating container '%s' ...\n", container);
    if (restart) {
        printf("==> Restart policy: unless-stopped\n");
        rc = run_cmd("docker create --platform linux/%s --name %s -h %s --restart unless-stopped -it %s /bin/bash",
                     docker_arch, container, prefix, image);
    } else {
        rc = run_cmd("docker create --platform linux/%s --name %s -h %s -it %s /bin/bash",
                     docker_arch, container, prefix, image);
    }
    if (rc != 0)
        die("docker create failed with exit code %d", rc);

    /* Save state */
    json_value *entry = json_new_object();
    json_object_set(entry, "distro", json_new_string(distro_name));
    json_object_set(entry, "architecture", json_new_string(arch));
    json_object_set(entry, "version", json_new_string(version));
    json_object_set(entry, "container", json_new_string(container));
    json_object_set(entry, "image", json_new_string(image));
    json_object_set(state, prefix, entry);
    save_state();

    printf("==> Done. Run '" PROGNAME " run %s' to enter the container.\n", prefix);
}

/* ─── Run ─────────────────────────────────────────────────────────────────── */

static void cmd_run(int argc, char **argv) {
    if (argc < 1)
        die("usage: " PROGNAME " run <prefix>");

    const char *prefix = argv[0];
    json_value *entry = json_object_get(state, prefix);
    if (!entry)
        die("no container found with prefix '%s'.", prefix);

    const char *container = json_string(json_object_get(entry, "container"));
    if (!container)
        die("corrupt state entry for prefix '%s'.", prefix);

    /* Check container exists */
    char buf[256];
    int rc = run_cmd_capture(buf, sizeof(buf), "docker inspect --format '{{.State.Status}}' %s 2>/dev/null", container);
    if (rc != 0 || buf[0] == '\0')
        die("container '%s' does not exist in Docker. It may have been removed externally.", container);

    /* Start if not running */
    if (strcmp(buf, "running") != 0) {
        printf("==> Starting and attaching to %s ...\n", container);
        /* Use docker start -ia to start interactively and attach */
        char cmd[512];
        snprintf(cmd, sizeof(cmd), "docker start -ia %s", container);
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        die("execl failed");
    }

    printf("==> Attaching to %s ...\n", container);
    /* Container is already running, attach with exec */
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "docker exec -it %s /bin/bash", container);
    execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
    die("execl failed");
}

/* ─── List ─────────────────────────────────────────────────────────────────── */

static char *format_size(long long bytes) {
    static char buf[32];
    const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    int u = 0;
    double size = bytes;
    while (size >= 1024.0 && u < 4) { size /= 1024.0; u++; }
    if (u == 0)
        snprintf(buf, sizeof(buf), "%lldB", bytes);
    else
        snprintf(buf, sizeof(buf), "%.1f%s", size, units[u]);
    return buf;
}

static void cmd_list(void) {
    if (state->object.count == 0) {
        printf("No containers installed yet. Run '" PROGNAME " install <distro> <arch> <version> <prefix>' to get started.\n");
        return;
    }

    printf("%-20s %-14s %-14s %-12s %-10s %s\n",
           "PREFIX", "DISTRO", "VERSION", "ARCHITECTURE", "SIZE", "STATUS");
    printf("%-20s %-14s %-14s %-12s %-10s %s\n",
           "------", "------", "-------", "------------", "----", "------");

    for (int i = 0; i < state->object.count; i++) {
        const char *prefix = state->object.keys[i];
        json_value *entry = state->object.vals[i];

        const char *distro = json_string(json_object_get(entry, "distro"));
        const char *version = json_string(json_object_get(entry, "version"));
        const char *arch = json_string(json_object_get(entry, "architecture"));
        const char *container = json_string(json_object_get(entry, "container"));

        char size_str[32] = "N/A";
        char status_str[32] = "N/A";

        if (container) {
            char buf[256];
            int rc = run_cmd_capture(buf, sizeof(buf),
                "docker inspect --format '{{.State.Status}}' %s 2>/dev/null", container);
            if (rc == 0 && buf[0] != '\0') {
                snprintf(status_str, sizeof(status_str), "%s", buf);

                char size_buf[64];
                int src = run_cmd_capture(size_buf, sizeof(size_buf),
                    "docker inspect --format '{{.SizeRw}}' %s 2>/dev/null", container);
                if (src == 0 && size_buf[0] != '\0') {
                    long long sz = atoll(size_buf);
                    char *fmt = format_size(sz);
                    snprintf(size_str, sizeof(size_str), "%s", fmt);
                } else {
                    snprintf(size_str, sizeof(size_str), "0B");
                }
            } else {
                snprintf(status_str, sizeof(status_str), "removed");
            }
        }

        printf("%-20s %-14s %-14s %-12s %-10s %s\n",
               prefix, distro ? distro : "?", version ? version : "?",
               arch ? arch : "?", size_str, status_str);
    }
}

/* ─── Sync ─────────────────────────────────────────────────────────────────── */

static void cmd_sync(int argc, char **argv) {
    if (argc < 2)
        die("usage: " PROGNAME " sync <prefix> <filepath>");

    const char *prefix = argv[0];
    const char *filepath = argv[1];
    
    json_value *entry = json_object_get(state, prefix);
    if (!entry)
        die("no container found with prefix '%s'.", prefix);

    const char *container = json_string(json_object_get(entry, "container"));
    if (!container)
        die("corrupt state entry for prefix '%s'.", prefix);

    /* Check if file exists */
    if (!file_exists(filepath))
        die("file '%s' does not exist.", filepath);

    /* Check if container is running, start it if needed */
    char buf[256];
    int rc = run_cmd_capture(buf, sizeof(buf), "docker inspect --format '{{.State.Status}}' %s 2>/dev/null", container);
    if (rc != 0 || buf[0] == '\0')
        die("container '%s' does not exist.", container);
    
    if (strcmp(buf, "running") != 0) {
        printf("==> Starting container '%s' ...\n", container);
        rc = run_cmd("docker start %s", container);
        if (rc != 0)
            die("failed to start container");
    }

    /* Create /shared directory in the container */
    rc = run_cmd("docker exec %s mkdir -p /shared 2>/dev/null", container);
    if (rc != 0)
        die("failed to create /shared directory in container");

    /* Extract filename from path */
    const char *filename = strrchr(filepath, '/');
    filename = filename ? filename + 1 : filepath;

    printf("==> Copying %s to container's /shared/%s ...\n", filepath, filename);
    rc = run_cmd("docker cp %s %s:/shared/%s", filepath, container, filename);
    if (rc != 0)
        die("failed to copy file to container");

    printf("==> File copied to /shared/%s in container.\n", filename);
}

/* ─── GetSync ──────────────────────────────────────────────────────────────── */

static void cmd_getsync(int argc, char **argv) {
    if (argc < 3)
        die("usage: " PROGNAME " getsync <prefix> <filename> <directory>");

    const char *prefix = argv[0];
    const char *filename = argv[1];
    const char *directory = argv[2];
    
    json_value *entry = json_object_get(state, prefix);
    if (!entry)
        die("no container found with prefix '%s'.", prefix);

    const char *container = json_string(json_object_get(entry, "container"));
    if (!container)
        die("corrupt state entry for prefix '%s'.", prefix);

    /* Create target directory if needed */
    mkdir(directory, 0755);

    /* Check if container is running, start it if needed */
    char buf[256];
    int rc = run_cmd_capture(buf, sizeof(buf), "docker inspect --format '{{.State.Status}}' %s 2>/dev/null", container);
    if (rc != 0 || buf[0] == '\0')
        die("container '%s' does not exist.", container);
    
    if (strcmp(buf, "running") != 0) {
        printf("==> Starting container '%s' ...\n", container);
        rc = run_cmd("docker start %s", container);
        if (rc != 0)
            die("failed to start container");
    }

    printf("==> Copying %s from container's /shared to %s ...\n", filename, directory);
    rc = run_cmd("docker cp %s:/shared/%s %s/", container, filename, directory);
    if (rc != 0)
        die("failed to copy file from container");

    printf("==> File %s copied to %s.\n", filename, directory);
}

/* ─── Remove ──────────────────────────────────────────────────────────────── */

static void cmd_remove(int argc, char **argv) {
    if (argc < 1)
        die("usage: " PROGNAME " remove <prefix>");

    const char *prefix = argv[0];
    json_value *entry = json_object_get(state, prefix);
    if (!entry)
        die("no container found with prefix '%s'.", prefix);

    
    const char *container = json_string(json_object_get(entry, "container"));
    if (container) {
        printf("==> Stopping and removing container '%s' ...\n", container);
        run_cmd("docker rm -f %s 2>/dev/null", container);
    }

    json_object_del(state, prefix);
    save_state();
    printf("==> Removed '%s'.\n", prefix);
}

/* ─── Main ────────────────────────────────────────────────────────────────── */

int main(int argc, char **argv) {
    init_paths();
    load_distros();
    load_state();

    const char *cmd = (argc > 1) ? argv[1] : "help";
    char **sub_argv = (argc > 2) ? argv + 2 : NULL;
    int sub_argc = (argc > 2) ? argc - 2 : 0;

    if (strcmp(cmd, "install") == 0 || strcmp(cmd, "i") == 0)
        cmd_install(sub_argc, sub_argv);
    else if (strcmp(cmd, "run") == 0 || strcmp(cmd, "r") == 0)
        cmd_run(sub_argc, sub_argv);
    else if (strcmp(cmd, "sync") == 0)
        cmd_sync(sub_argc, sub_argv);
    else if (strcmp(cmd, "getsync") == 0)
        cmd_getsync(sub_argc, sub_argv);
    else if (strcmp(cmd, "list") == 0 || strcmp(cmd, "l") == 0)
        cmd_list();
    else if (strcmp(cmd, "remove") == 0 || strcmp(cmd, "rm") == 0)
        cmd_remove(sub_argc, sub_argv);
    else if (strcmp(cmd, "help") == 0 || strcmp(cmd, "h") == 0 ||
             strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0)
        cmd_help();
    else
        die("unknown command '%s'. Run '" PROGNAME " --help' for usage.", cmd);

    return 0;
}
