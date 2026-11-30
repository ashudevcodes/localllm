#include "platform.h"

#include "fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

bool path_exists(const char *path) { return access(path, F_OK) == 0; }

char *read_entire_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    long length;
    char *data;
    if (!fp)
        return NULL;
    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        return NULL;
    }
    length = ftell(fp);
    if (length < 0 || fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        return NULL;
    }
    data = malloc((size_t)length + 1);
    if (!data)
    {
        fclose(fp);
        return NULL;
    }
    if (fread(data, 1, (size_t)length, fp) != (size_t)length)
    {
        free(data);
        fclose(fp);
        return NULL;
    }
    data[length] = '\0';
    fclose(fp);
    return data;
}
