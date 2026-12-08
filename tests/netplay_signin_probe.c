/* Drives recomp-net's public account API through one Discord sign-in against
 * the HTTP fixture in test_netplay_signin.py. Exit 0 only when it signs in. */
#include "recomp_net/auth.h"

#include <stdio.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

int rnet_open_url(const char *url)
{
    return url && url[0]; /* The player approves in a browser the probe never opens. */
}

int main(int argc, char **argv)
{
    int n;
    if (argc != 3) return 2;
    rnet_account_set_secret_path(argv[2]);
    rnet_account_init(argv[1]);
    if (rnet_account_login_begin() != 0) return 3;
    for (n = 0; n < 6000 && rnet_account_state() == RNET_ACCOUNT_WAITING; ++n) {
#if defined(_WIN32)
        Sleep(10);
#else
        struct timespec delay = {0, 10000000};
        nanosleep(&delay, NULL);
#endif
    }
    if (rnet_account_state() != RNET_ACCOUNT_SIGNED_IN) {
        fprintf(stderr, "sign-in ended in state %d: %s\n", rnet_account_state(), rnet_account_error());
        return 1;
    }
    printf("signed in as %s\n", rnet_account_handle());
    return 0;
}
