#include <errno.h>
#include <fcntl.h>
#include <linux/watchdog.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

static int disarm(int watchdog)
{
    int disable = WDIOS_DISABLECARD;

    if (ioctl(watchdog, WDIOC_SETOPTIONS, &disable) == 0 ||
        write(watchdog, "V", 1) == 1) {
        if (close(watchdog) == 0)
            return 0;
    }
    perror("Disarm watchdog");
    return -1;
}

int main(void)
{
    const char script[] = "/usr/lib/xperia5-radio/provision-pool.sh";
    struct watchdog_info info;
    int timeout = 35;
    int status;

    if (access(script, R_OK) < 0) {
        perror(script);
        return 2;
    }
    int watchdog = open("/dev/watchdog0", O_WRONLY | O_CLOEXEC);
    if (watchdog < 0) {
        perror("Open watchdog");
        return 2;
    }
    if (ioctl(watchdog, WDIOC_GETSUPPORT, &info) < 0 ||
        !(info.options & WDIOF_MAGICCLOSE) ||
        (ioctl(watchdog, WDIOC_SETTIMEOUT, &timeout) < 0 &&
         ioctl(watchdog, WDIOC_GETTIMEOUT, &timeout) < 0) ||
        timeout < 10 || timeout > 60) {
        fputs("Cannot verify a usable watchdog timeout\n", stderr);
        disarm(watchdog);
        return 2;
    }

    printf("AP watchdog armed for %d seconds\n", timeout);
    fflush(stdout);
    pid_t child = fork();
    if (child == 0) {
        execl("/bin/bash", "bash", script, (char *)0);
        perror("Provision the modem memory pool");
        _exit(127);
    }
    if (child < 0) {
        perror("Fork");
        disarm(watchdog);
        return 2;
    }

    pid_t completed;
    do {
        completed = waitpid(child, &status, 0);
    } while (completed < 0 && errno == EINTR);
    if (disarm(watchdog) < 0 || completed < 0)
        return 2;
    puts("AP watchdog disarmed");
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return 1;
}
