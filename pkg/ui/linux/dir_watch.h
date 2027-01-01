// fm: tells the program when the folder it shows changes, through inotify. Everything here runs on
// the thread that polls the window. Changes come in bursts (an archive unpacking, a download being
// written), so they are announced once they have gathered for a moment, at most once a second.
#pragma once
#include <sys/inotify.h>

#define DIR_WATCH_GATHER_NS 150000000uLL
#define DIR_WATCH_EVERY_NS 1000000000uLL

static struct {
    int      fd, wd;
    bool     changed;  // Announced and not yet read. An open menu swallows the F12, this stays.
    uint64_t due_ns;   // When to announce what has gathered, or 0.
    uint64_t last_ns;
} g_dir_watch = { .fd = -1, .wd = -1 };

// The disks and the desktop's settings, in the same inotify. Plugging a disk in changes /dev/disk, and
// mounting one makes /proc/self/mounts report POLLPRI.
static struct {
    int      dev_wd, conf_wd, mounts;
    bool     started;
    uint64_t gathered, ready;  // 1 is disks, 2 is settings.
    uint64_t due_ns;
} g_sys_watch = { .dev_wd = -1, .conf_wd = -1, .mounts = -1 };

static void sys_watch_note(uint64_t what) {
    g_sys_watch.gathered |= what;
    if (!g_sys_watch.due_ns) g_sys_watch.due_ns = mono_ns() + 400000000uLL;
}

static void sys_watch_start(void) {
    if (g_sys_watch.started || g_dir_watch.fd < 0) return;
    g_sys_watch.started = true;
    g_sys_watch.dev_wd = inotify_add_watch(g_dir_watch.fd, "/dev/disk/by-uuid", IN_CREATE | IN_DELETE | IN_MOVED_TO);
    const char *base = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    char path[PATH_MAX];
    int n = base && *base ? snprintf(path, sizeof(path), "%s/dconf", base) : snprintf(path, sizeof(path), "%s/.config/dconf", home ? home : "");
    if (n > 0 && (size_t)n < sizeof(path))
        g_sys_watch.conf_wd = inotify_add_watch(g_dir_watch.fd, path, IN_MOVED_TO | IN_CLOSE_WRITE);
    g_sys_watch.mounts = open("/proc/self/mounts", O_RDONLY | O_CLOEXEC);
}

static bool dir_watch_drain(void) {
    alignas(struct inotify_event) char buf[16384];
    bool ours = false;
    for (;;) {
        ssize_t n = read(g_dir_watch.fd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return ours;
        for (char *p = buf; p < buf + n;) {
            const struct inotify_event *ev = (const struct inotify_event *)(void *)p;
            if (ev->wd >= 0 && ev->wd == g_sys_watch.dev_wd) sys_watch_note(1u);
            if (ev->wd >= 0 && ev->wd == g_sys_watch.conf_wd) sys_watch_note(2u);
            if (ev->wd == g_dir_watch.wd || (ev->mask & IN_Q_OVERFLOW)) ours = true;
            if (ev->wd == g_dir_watch.wd && (ev->mask & IN_IGNORED)) g_dir_watch.wd = -1;
            p += sizeof(*ev) + ev->len;
        }
    }
}

static void dir_watch_read(void) {
    if (!dir_watch_drain() || g_dir_watch.due_ns) return;
    uint64_t soon = mono_ns() + DIR_WATCH_GATHER_NS, next = g_dir_watch.last_ns + DIR_WATCH_EVERY_NS;
    g_dir_watch.due_ns = g_dir_watch.last_ns && next > soon ? next : soon;
}

static int dir_watch_timeout(int timeout) {
    uint64_t due = g_dir_watch.due_ns;
    if (g_sys_watch.due_ns && (!due || g_sys_watch.due_ns < due)) due = g_sys_watch.due_ns;
    if (!due) return timeout;
    int left = ms_until(due, mono_ns());
    return timeout < 0 || left < timeout ? left : timeout;
}

static void dir_watch_announce(LinuxShell *s, uint64_t now) {
    if (g_sys_watch.due_ns && now >= g_sys_watch.due_ns) {
        g_sys_watch.ready |= g_sys_watch.gathered;
        g_sys_watch.gathered = g_sys_watch.due_ns = 0u;
        ui_linux_push(s, (HostEvent){ .kind = EV_KEY, .a = UI_KEY_F12, .t_ns = now });
    }
    if (!g_dir_watch.due_ns || now < g_dir_watch.due_ns) return;
    g_dir_watch.due_ns = 0u;
    g_dir_watch.last_ns = now;
    g_dir_watch.changed = true;
    ui_linux_push(s, (HostEvent){ .kind = EV_KEY, .a = UI_KEY_F12, .t_ns = now });
}

// Watches this folder instead of the one before, and forgets what happened there.
uint64_t blood_ui_watch_dir(const uint8_t *path, uint64_t len) {
    if (!path || len == 0u || len >= PATH_MAX) return 0uLL;
    if (g_dir_watch.fd < 0) g_dir_watch.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (g_dir_watch.fd < 0) return 0uLL;
    sys_watch_start();
    if (g_dir_watch.wd >= 0) (void)inotify_rm_watch(g_dir_watch.fd, g_dir_watch.wd);
    (void)dir_watch_drain();
    g_dir_watch.changed = false;
    g_dir_watch.due_ns = 0u;
    char name[PATH_MAX];
    memcpy(name, path, (size_t)len);
    name[len] = '\0';
    g_dir_watch.wd = inotify_add_watch(g_dir_watch.fd, name,
        IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB
            | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR);
    return g_dir_watch.wd >= 0 ? 1uLL : 0uLL;
}

uint64_t blood_ui_dir_changed(void) {
    bool was = g_dir_watch.changed;
    g_dir_watch.changed = false;
    return was ? 1uLL : 0uLL;
}

uint64_t blood_ui_system_changed(void) {
    uint64_t was = g_sys_watch.ready;
    g_sys_watch.ready = 0u;
    return was;
}
