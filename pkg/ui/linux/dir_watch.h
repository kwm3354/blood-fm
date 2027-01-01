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

static bool dir_watch_drain(void) {
    alignas(struct inotify_event) char buf[16384];
    bool ours = false;
    for (;;) {
        ssize_t n = read(g_dir_watch.fd, buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return ours;
        for (char *p = buf; p < buf + n;) {
            const struct inotify_event *ev = (const struct inotify_event *)(void *)p;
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
    if (!g_dir_watch.due_ns) return timeout;
    int left = ms_until(g_dir_watch.due_ns, mono_ns());
    return timeout < 0 || left < timeout ? left : timeout;
}

static void dir_watch_announce(LinuxShell *s, uint64_t now) {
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
