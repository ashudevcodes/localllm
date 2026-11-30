#include "platform.h"

#include "net.h"
#include "process.h"

#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

bool http_probe(const char *url, long max_time)
{
    char max_time_text[16];
    snprintf(max_time_text, sizeof(max_time_text), "%ld", max_time);
    char *argv[] = {"curl", "-fsSL",     "--max-time", max_time_text,
                    "-o",   "/dev/null", (char *)url,  NULL};
    return run_quiet(argv) == 0;
}

bool port_is_free(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    int result;
    if (fd < 0)
        return false;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    result = bind(fd, (struct sockaddr *)&addr, sizeof(addr));
    close(fd);
    return result == 0;
}
