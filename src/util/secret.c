#include "platform.h"

#include "log.h"
#include "secret.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void write_or_read_secret(const char *path, char *secret, size_t capacity)
{
    FILE *fp = fopen(path, "r");
    if (fp)
    {
        if (fgets(secret, (int)capacity, fp))
        {
            secret[strcspn(secret, "\r\n")] = '\0';
            fclose(fp);
            if (strlen(secret) >= 32)
                return;
        }
        else
        {
            fclose(fp);
        }
    }

    if (capacity < 65)
        fail("Secret buffer is too small.");

    unsigned char bytes[32];
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0)
        fail("Cannot open /dev/urandom: %s", strerror(errno));
    size_t got = 0;
    while (got < sizeof(bytes))
    {
        ssize_t n = read(fd, bytes + got, sizeof(bytes) - got);
        if (n > 0)
            got += (size_t)n;
        else if (n < 0 && errno == EINTR)
            continue;
        else
        {
            close(fd);
            fail("Could not read secure random bytes.");
        }
    }
    close(fd);

    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(bytes); ++i)
    {
        secret[i * 2] = hex[bytes[i] >> 4];
        secret[i * 2 + 1] = hex[bytes[i] & 0x0f];
    }
    secret[64] = '\0';

    int out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (out < 0)
        fail("Cannot store secret at %s: %s", path, strerror(errno));
    size_t len = strlen(secret);
    if (write(out, secret, len) != (ssize_t)len || write(out, "\n", 1) != 1)
    {
        close(out);
        fail("Could not write secret file %s.", path);
    }
    close(out);
    (void)chmod(path, 0600);
}
