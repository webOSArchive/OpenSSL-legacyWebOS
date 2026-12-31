/* luna-tls13 launcher-env scrub  (org.webosinternals.luna-tls13-phone, webOS 2.x)
 * ---------------------------------------------------------------------------
 * luna-tls13 starts LunaSysMgr with three additions to its environment:
 *     LD_PRELOAD=... /usr/lib/ssl11/libssl_compat.so
 *     LD_LIBRARY_PATH=/usr/lib/ssl11
 *     LD_BIND_NOW=1
 * ld.so reads all three while loading LunaSysMgr and never looks at them again,
 * but they stay in the environment and leak into every child LunaSysMgr spawns.
 *
 * That becomes fatal after the first PDK app launch.  Stock 2.2.4
 * IpcServer::launchNativeProcess() does setenv("LD_PRELOAD", "libpvrtc.so") in
 * the PARENT before fork(), then unsets only LD_LIBRARY_PATH.  From then on every
 * child gets LD_PRELOAD=libpvrtc.so plus our LD_BIND_NOW=1, and eager binding of
 * libpvrtc's undefined NApp_* symbols kills it at load (exit 127).  App removal
 * runs `ipkg ... remove` directly (g_spawn_async, NULL envp) -- not through
 * setcpushares-task -- so no wrapper covers it: the app leaves the launcher but
 * its files stay, and it comes back after a Luna restart.
 *
 * Fix: preload this library into LunaSysMgr.  Its constructor runs after ld.so
 * has consumed the variables and before main(), and removes exactly our
 * additions, so children see the stock environment.  LunaSysMgr itself is
 * already bound; WebAppMgr is forked without exec, so it is too.
 *
 * Must only need GLIBC_2.4 symbols (the device has glibc 2.8).
 * Rebuild luna-env-scrub.bin (check with readelf -V):
 *   arm-linux-gnueabi-gcc -march=armv7-a -marm -Os -Wall -Wextra -fPIC -shared \
 *     -nostartfiles -fno-stack-protector -Wl,--hash-style=both -Wl,-z,norelro \
 *     -Wl,-soname,libluna_tls13_env.so -s -o luna-env-scrub.bin luna-env-scrub.c
 */
#include <stdlib.h>
#include <string.h>

/* Drop every space/colon-separated token of $name containing one of needles. */
static void strip_tokens(const char *name, const char *const *needles, char sep)
{
    const char *p = getenv(name);
    char *out;
    size_t n = 0;
    int changed = 0;

    if (!p)
        return;
    out = malloc(strlen(p) + 2);
    if (!out)
        return;

    while (*p) {
        size_t len = strcspn(p, " :"), i;
        int drop = 0;
        if (len) {
            memcpy(out + n, p, len);
            out[n + len] = '\0';
            for (i = 0; needles[i]; i++)
                if (strstr(out + n, needles[i]))
                    drop = 1;
            if (drop) {
                changed = 1;
            } else {
                n += len;
                out[n++] = sep;
            }
        }
        p += len;
        if (*p)
            p++;
    }
    if (changed) {
        if (n) {
            out[n - 1] = '\0';
            setenv(name, out, 1);
        } else {
            unsetenv(name);
        }
    }
    free(out);
}

__attribute__((constructor))
static void luna_tls13_env_scrub(void)
{
    static const char *const preload[] = { "libssl_compat", "libluna_tls13_env", 0 };
    static const char *const libpath[] = { "/usr/lib/ssl11", 0 };

    unsetenv("LD_BIND_NOW");
    strip_tokens("LD_PRELOAD", preload, ' ');
    strip_tokens("LD_LIBRARY_PATH", libpath, ':');
}
