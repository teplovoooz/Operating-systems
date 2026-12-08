#define _XOPEN_SOURCE 700

#include <errno.h>
#include <ftw.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct file
{
    char *path;
    struct stat info;
    uint64_t hash;
    int replaced;
};

static struct file *files;
static size_t count;
static size_t capacity;

static int report(const char *path, const char *message)
{
    fprintf(stderr, "%s: %s\n", path, message);
    return 1;
}

static int check_file(const struct file *file)
{
    struct stat now;
    if (lstat(file->path, &now) == -1)
    {
        return report(file->path, strerror(errno));
    }

    if (!S_ISREG(now.st_mode) || now.st_dev != file->info.st_dev ||
        now.st_ino != file->info.st_ino || now.st_size != file->info.st_size ||
        now.st_mtim.tv_sec != file->info.st_mtim.tv_sec ||
        now.st_mtim.tv_nsec != file->info.st_mtim.tv_nsec)
    {
        return report(file->path, "файл изменился во время работы");
    }

    return 0;
}

static int hash_file(const char *path, uint64_t *result)
{
    FILE *stream = fopen(path, "rb");
    if (!stream)
    {
        return report(path, strerror(errno));
    }

    unsigned char buffer[8192];
    uint64_t hash = UINT64_C(14695981039346656037);
    size_t length;

    while ((length = fread(buffer, 1, sizeof buffer, stream)) != 0)
    {
        for (size_t i = 0; i < length; ++i)
        {
            hash ^= buffer[i];
            hash *= UINT64_C(1099511628211);
        }
    }

    int failed = ferror(stream);
    fclose(stream);
    if (failed)
    {
        return report(path, "ошибка чтения");
    }

    *result = hash;
    return 0;
}

static int collect(const char *path, const struct stat *info, int type,
                   struct FTW *position)
{
    (void)position;

    if (type == FTW_DNR || type == FTW_NS)
    {
        return report(path, "не удалось прочитать каталог или сведения о файле");
    }

    if (type != FTW_F || !S_ISREG(info->st_mode))
    {
        return 0;
    }

    uint64_t hash;
    if (hash_file(path, &hash))
    {
        return 1;
    }

    if (count == capacity)
    {
        size_t next;
        if (capacity != 0)
        {
            next = 2 * capacity;
        }
        else
        {
            next = 64;
        }

        if (next < capacity || next > SIZE_MAX / sizeof *files)
        {
            return report(path, "слишком много файлов");
        }

        struct file *larger = realloc(files, next * sizeof *files);
        if (!larger)
        {
            return report(path, strerror(errno));
        }

        files = larger;
        capacity = next;
    }

    char *copy = strdup(path);
    if (!copy)
    {
        return report(path, strerror(errno));
    }

    struct file file = {copy, *info, hash, 0};
    if (check_file(&file))
    {
        free(copy);
        return 1;
    }

    files[count++] = file;
    return 0;
}

static int compare_keys(const struct file *a, const struct file *b)
{
    if (a->info.st_dev != b->info.st_dev)
    {
        if (a->info.st_dev < b->info.st_dev)
        {
            return -1;
        }
        else
        {
            return 1;
        }
    }

    if (a->info.st_size != b->info.st_size)
    {
        if (a->info.st_size < b->info.st_size)
        {
            return -1;
        }
        else
        {
            return 1;
        }
    }

    if (a->hash > b->hash)
    {
        return 1;
    }
    if (a->hash < b->hash)
    {
        return -1;
    }
    return 0;
}

static int compare_files(const void *left, const void *right)
{
    const struct file *a = left;
    const struct file *b = right;
    int order = compare_keys(a, b);

    if (order != 0)
    {
        return order;
    }
    else
    {
        return strcmp(a->path, b->path);
    }
}

static int equal_content(const char *a, const char *b)
{
    FILE *first = fopen(a, "rb");
    if (!first)
    {
        report(a, strerror(errno));
        return -1;
    }

    FILE *second = fopen(b, "rb");
    if (!second)
    {
        report(b, strerror(errno));
        fclose(first);
        return -1;
    }

    unsigned char left[8192], right[8192];
    int equal;

    for (;;)
    {
        size_t n = fread(left, 1, sizeof left, first);
        size_t m = fread(right, 1, sizeof right, second);

        if (ferror(first) || ferror(second))
        {
            if (ferror(first))
            {
                report(a, "ошибка чтения");
            }
            else
            {
                report(b, "ошибка чтения");
            }
            equal = -1;
            break;
        }

        equal = n == m && memcmp(left, right, n) == 0;
        if (!equal || n < sizeof left)
        {
            break;
        }
    }

    fclose(first);
    fclose(second);
    return equal;
}

static int replace_file(const char *source, const char *target)
{
    const char *slash = strrchr(target, '/');
    size_t prefix;
    if (slash)
    {
        prefix = (size_t)(slash - target + 1);
    }
    else
    {
        prefix = 0;
    }
    char suffix[] = ".hardlinks-XXXXXX";

    char *tmp = malloc(prefix + sizeof suffix + sizeof "/ref");
    if (!tmp)
    {
        return report(target, strerror(errno));
    }

    memcpy(tmp, target, prefix);
    memcpy(tmp + prefix, suffix, sizeof suffix);

    if (!mkdtemp(tmp))
    {
        int failed = report(target, strerror(errno));
        free(tmp);
        return failed;
    }

    size_t end = strlen(tmp);
    memcpy(tmp + end, "/ref", sizeof "/ref");

    int failed = 0;
    if (link(source, tmp) == -1)
    {
        failed = report(target, strerror(errno));
    }
    else if (rename(tmp, target) == -1)
    {
        failed = report(target, strerror(errno));
        if (unlink(tmp) == -1)
        {
            report(tmp, strerror(errno));
        }
    }

    tmp[end] = '\0';
    if (rmdir(tmp) == -1)
    {
        failed = report(tmp, strerror(errno));
    }

    free(tmp);
    return failed;
}

static int deduplicate(void)
{
    if (count < 2)
    {
        return 0;
    }

    qsort(files, count, sizeof *files, compare_files);

    int failed = 0;
    for (size_t i = 1, start = 0; i < count; ++i)
    {
        if (compare_keys(&files[i], &files[start]) != 0)
        {
            start = i;
            continue;
        }

        for (size_t j = start; j < i; ++j)
        {
            if (files[j].replaced)
            {
                continue;
            }

            if (check_file(&files[j]) || check_file(&files[i]))
            {
                failed = 1;
                break;
            }

            if (files[i].info.st_ino == files[j].info.st_ino)
            {
                files[i].replaced = 1;
                break;
            }

            int equal = equal_content(files[j].path, files[i].path);
            if (equal < 0)
            {
                failed = 1;
                break;
            }

            if (!equal)
            {
                continue;
            }

            if (check_file(&files[j]) || check_file(&files[i]) ||
                replace_file(files[j].path, files[i].path))
            {
                failed = 1;
            }
            else
            {
                files[i].replaced = 1;
                printf("%s -> %s\n", files[i].path, files[j].path);
            }
            break;
        }
    }

    return failed;
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "Использование: %s КАТАЛОГ\n", argv[0]);
        return EXIT_FAILURE;
    }

    struct stat directory;
    if (lstat(argv[1], &directory) == -1)
    {
        return report(argv[1], strerror(errno));
    }

    if (!S_ISDIR(directory.st_mode))
    {
        return report(argv[1], "ожидается каталог");
    }

    int result = nftw(argv[1], collect, 16, FTW_PHYS);
    if (result == -1)
    {
        report(argv[1], strerror(errno));
    }

    if (result == 0)
    {
        result = deduplicate();
    }

    for (size_t i = 0; i < count; ++i)
    {
        free(files[i].path);
    }

    free(files);

    if (result != 0)
    {
        return EXIT_FAILURE;
    }
    else
    {
        return EXIT_SUCCESS;
    }
}
