/* IZZATscripts self-contained game app launcher.
 * Bundle layout (built by tools/macapp/build_app.sh):
 *   Contents/MacOS/launcher, port-runner, dxil-metald
 *   Contents/Resources/game/<exe>          the game (saves in game/SaveData)
 *   Contents/Resources/data/               virtual C:, shader/AOT caches, logs, F10 captures
 *   Contents/Resources/launch.conf         line 1: exe name; "steam" line: needs Steam for Mac
 * Sets the same environment as `izz run`, checks Steam and Apple's Metal Toolchain, then exec()s port-runner
 * in-process so the app keeps its own Dock icon and macOS privacy permissions. */
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <libgen.h>

static char contents[PATH_MAX];

static void alert(const char *msg) {
    char cmd[4096];
    snprintf(cmd, sizeof cmd, "/usr/bin/osascript -e 'display alert \"Game launcher\" message \"%s\" as critical' >/dev/null 2>&1", msg);
    system(cmd);
}
static void path(char *out, const char *rel) { snprintf(out, PATH_MAX, "%s/%s", contents, rel); }
static void mk(const char *rel) {
    char p[PATH_MAX], cmd[PATH_MAX + 32]; path(p, rel);
    snprintf(cmd, sizeof cmd, "/bin/mkdir -p '%s'", p); system(cmd);
}
static void setp(const char *k, const char *rel) { char p[PATH_MAX]; path(p, rel); setenv(k, p, 1); }

int main(int argc, char **argv) {
    char exe[PATH_MAX]; uint32_t n = sizeof exe;
    if (_NSGetExecutablePath(exe, &n) != 0) return 1;
    char real[PATH_MAX]; if (!realpath(exe, real)) return 1;
    strcpy(contents, dirname(dirname(real)));  /* .../Contents */

    char conf[PATH_MAX], game_exe[256] = {0}; path(conf, "Resources/launch.conf");
    FILE *f = fopen(conf, "r");
    if (!f || !fgets(game_exe, sizeof game_exe, f)) { alert("The app cannot read its own files. Allow access to the drive in System Settings > Privacy & Security > Files and Folders, then open it again."); return 1; }
    game_exe[strcspn(game_exe, "\r\n")] = 0;
    char opt[64]; int steam = 0;
    while (fgets(opt, sizeof opt, f)) if (!strncmp(opt, "steam", 5)) steam = 1;
    fclose(f);

    if (steam && system("/usr/bin/pgrep -x steam_osx >/dev/null") != 0) {
        alert("Start Steam for Mac and sign in with the account that owns the game, then open the game again.");
        return 5;
    }
    if (system("/usr/bin/xcrun --sdk macosx --find metallib >/dev/null 2>&1") != 0) {
        alert("Apple's Metal Toolchain is missing (an Xcode update can remove it). Install it in Terminal with: xcodebuild -downloadComponent MetalToolchain");
        return 2;
    }

    char stamp[32]; time_t t = time(NULL); strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    char logs[64], crash[64], caps[64];
    snprintf(logs, sizeof logs, "Resources/data/runs/%s/logs", stamp);
    snprintf(crash, sizeof crash, "Resources/data/runs/%s/crash", stamp);
    snprintf(caps, sizeof caps, "Resources/data/captures/%s", stamp);
    mk(logs); mk(crash); mk(caps); mk("Resources/data/drive_c"); mk("Resources/data/cache/shaders");
    mk("Resources/data/cache/pso"); mk("Resources/data/cache/aot"); mk("Resources/game/SaveData");

    setp("PORT_LOG_DIR", logs); setp("PORT_CRASH_DIR", crash); setp("IZZ_FRAME_TRACE", caps);
    setp("PORT_SHADER_CACHE", "Resources/data/cache/shaders"); setp("PORT_PSO_CACHE", "Resources/data/cache/pso");
    setp("PORT_AOT_DIR", "Resources/data/cache/aot"); setp("PORT_STEAM_LOCAL_SAVES", "Resources/game/SaveData");
    setenv("PORT_AOT_STRICT", "report", 1); setenv("RUST_BACKTRACE", "1", 1);
    setenv("PORT_STEAM_REQUIRE_NATIVE", "1", 1);   /* ownership checked by the real Steam client */
    setenv("AW2_ACTIVATE", "1", 1);
    setenv("MTL_HUD_ENABLED", "1", 1);             /* Metal Performance HUD */
    setenv("AW2_LEGACY_BARRIERS", "0", 0);         /* fine-grained barriers (patches 0013/0016/0020) */
    setenv("PORT_SHADER_COMPILER", "native", 0);

    /* stdout/stderr -> run log */
    char out[PATH_MAX], rel[96]; snprintf(rel, sizeof rel, "Resources/data/runs/%s/output.log", stamp); path(out, rel);
    int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }

    char runner[PATH_MAX], pe[PATH_MAX], dc[PATH_MAX], game_rel[PATH_MAX];
    path(runner, "MacOS/port-runner"); snprintf(game_rel, sizeof game_rel, "Resources/game/%s", game_exe);
    path(pe, game_rel); path(dc, "Resources/data/drive_c");
    char rundir[PATH_MAX]; snprintf(rel, sizeof rel, "Resources/data/runs/%s", stamp); path(rundir, rel); chdir(rundir);
    char *args[] = {runner, "--pe", pe, "--drive-c", dc, NULL};
    fprintf(stderr, "launching %s %s\n", runner, pe);
    execv(runner, args);
    perror("execv port-runner");
    alert("The game runtime could not start. See Contents/Resources/data/runs for the log.");
    return 1;
}
