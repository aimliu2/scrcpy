// Prints the PS4 controller's battery level over Bluetooth, then exits.
#include "ds4.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void on_state(const struct ds4_state *s, void *userdata) {
    (void) userdata;
    if (s->battery < 0) {
        printf("Battery: unknown, the controller reports a charging error\n");
        exit(1);
    }
    printf("Battery: about %d%%%s\n", s->battery, s->cable ? " (cable connected)" : "");
    if (s->battery <= 25) printf("LOW: charge it before testing.\n");
    exit(0);
}

static void on_status(const char *status, bool connected, void *userdata) {
    (void) userdata;
    static char last[128];
    if (connected || !strcmp(last, status)) return;
    snprintf(last, sizeof(last), "%s", status);
    printf("%s\n", status);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    struct ds4_callbacks cbs = {.on_state = on_state, .on_status = on_status};
    if (!ds4_start(&cbs)) return 1;
    sleep(15);
    printf("No battery reading after 15 seconds.\n");
    return 1;
}
