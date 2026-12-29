#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <io.h>
#include <wchar.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <SDL.h>
#endif
#include <dirent.h>

#include "file.h"

#define PATH_LENGTH 1024

#ifdef _MSC_VER
#define THREAD_LOCAL __declspec(thread)
#else
#define THREAD_LOCAL _Thread_local
#endif

#ifdef _WIN32
#define MODE_LENGTH 8

static bool to_wide(const char *utf8, WCHAR *wide, int length)
{
    return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, length) > 0;
}
#endif

bool file_is_mac_app(const char *base)
{
#ifdef __APPLE__
    return strstr(base, ".app/Contents/Resources/") != NULL;
#else
    return false;
#endif
}

#ifdef __APPLE__
/* macOS can start the same app from a different path each time, so link to its data again. */
static bool use_application_support(const char *base)
{
    char data[PATH_LENGTH];
    struct stat entry;
    char *folder = SDL_GetPrefPath(NULL, "Overclocked");
    bool ready = (folder != NULL) && (chdir(folder) == 0);

    SDL_free(folder);
    if (!ready || (snprintf(data, sizeof(data), "%sdata", base) >= (int)sizeof(data)))
        return false;
    if (lstat("data", &entry) == 0)
    {
        if (!S_ISLNK(entry.st_mode) || (unlink("data") != 0))
            return false;
    }
    else if (errno != ENOENT)
        return false;
    return symlink(data, "data") == 0;
}
#endif

bool file_use_game_folder(const char *base)
{
#ifdef __APPLE__
    if (file_is_mac_app(base))
        return use_application_support(base);
#endif
    char marker[1024];
    int length = snprintf(marker, sizeof(marker), "%sportable.txt", base);
    if (length < 0 || (size_t)length >= sizeof(marker))
        return false;
    /* A locked marker must not silently select the caller's save directory. */
    errno = 0;
    if (!file_exists(marker))
        return errno == ENOENT;
#ifdef _WIN32
    WCHAR path[PATH_LENGTH];
    return to_wide(base, path, PATH_LENGTH) && _wchdir(path) == 0;
#else
    return chdir(base) == 0;
#endif
}

FILE *file_open(const char *path, const char *mode)
{
#ifdef _WIN32
    WCHAR widePath[PATH_LENGTH], wideMode[MODE_LENGTH];

    if (!to_wide(path, widePath, PATH_LENGTH) || !to_wide(mode, wideMode, MODE_LENGTH))
        return NULL;
    return _wfopen(widePath, wideMode);
#else
    return fopen(path, mode);
#endif
}

void *file_read_optional(const char *path, size_t *size, bool *missing)
{
    return file_read_limited(path, size, missing, (size_t)-1);
}

void *file_read_limited(const char *path, size_t *size, bool *missing, size_t limit)
{
    FILE *file;
    char *data = NULL;
    long length;
    bool ok;

    *size = 0;
    errno = 0;
    file = file_open(path, "rb");
    *missing = (file == NULL) && (errno == ENOENT);
    if (file == NULL)
        return NULL;

    if ((fseek(file, 0, SEEK_END) == 0) && ((length = ftell(file)) >= 0) && ((size_t)length <= limit) &&
        (fseek(file, 0, SEEK_SET) == 0))
        data = (char *)malloc((size_t)length + 1);
    ok = (data != NULL) && (fread(data, 1, (size_t)length + 1, file) == (size_t)length) && !ferror(file);
    if ((fclose(file) != 0) || !ok)
    {
        free(data);
        return NULL;
    }
    data[length] = 0;
    *size = (size_t)length;
    return data;
}

bool file_is_local_path(const char *name)
{
    for (;;)
    {
        size_t length = strcspn(name, "/\\:");

        /* Windows also trims dots and spaces at the end of a component. */
        if ((length == 0) || (name[length - 1] == '.') || (name[length - 1] == ' '))
            return false;
        if (name[length] != '/')
            return name[length] == '\0';
        name += length + 1;
    }
}

void *file_read(const char *path, size_t *size)
{
    bool missing;
    void *data = file_read_optional(path, size, &missing);

    if (*size == 0)
    {
        free(data);
        return NULL;
    }
    return data;
}

bool file_exists(const char *path)
{
    FILE *file = file_open(path, "rb");

    if (file != NULL)
        fclose(file);
    return file != NULL;
}

bool file_is_folder(const char *path)
{
#ifdef _WIN32
    WCHAR wide[PATH_LENGTH];
    if (!to_wide(path, wide, PATH_LENGTH))
        return false;
    DWORD flags = GetFileAttributesW(wide);
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY) &&
           !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    struct stat info;
    return lstat(path, &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

bool file_find_in_folder(const char *folder, bool (*accepts)(const char *name, void *context), void *context)
{
    bool found = false;
#ifdef _WIN32
    WCHAR wide[PATH_LENGTH];
    char name[PATH_LENGTH];
    _WDIR *listing = to_wide(folder, wide, PATH_LENGTH) ? _wopendir(wide) : NULL;
    struct _wdirent *entry;

    while (!found && (listing != NULL) && ((entry = _wreaddir(listing)) != NULL))
        found = (WideCharToMultiByte(CP_UTF8, 0, entry->d_name, -1, name, PATH_LENGTH, NULL, NULL) > 0) &&
                accepts(name, context);
    if (listing != NULL)
        _wclosedir(listing);
#else
    DIR *listing = opendir(folder);
    struct dirent *entry;

    while (!found && (listing != NULL) && ((entry = readdir(listing)) != NULL))
        found = accepts(entry->d_name, context);
    if (listing != NULL)
        closedir(listing);
#endif
    return found;
}

typedef struct {
    char **names;
    size_t count, capacity;
} Listing;

static bool collect_name(const char *name, void *context)
{
    Listing *list = context;
    char *copy;

    if (list->count == list->capacity)
    {
        size_t capacity = list->capacity ? list->capacity * 2 : 16;
        char **grown = realloc(list->names, capacity * sizeof(char *));

        if (grown == NULL)
            return true;
        list->names = grown;
        list->capacity = capacity;
    }
    copy = malloc(strlen(name) + 1);
    if (copy == NULL)
        return true;
    list->names[list->count++] = strcpy(copy, name);
    return false;
}

static void free_listing(Listing *list)
{
    size_t i;

    for (i = 0; i < list->count; i++)
        free(list->names[i]);
    free(list->names);
    *list = (Listing){ 0 };
}

#ifdef _WIN32
/* One directory query supplies exact spelling and link flags for a small model and
   all its optional siblings. Larger folders and parents keep the direct lookup. */
static bool asset_entry(const WCHAR *path, bool leaf, WIN32_FIND_DATAW *entry)
{
    enum { CAPACITY = 32 };
    static THREAD_LOCAL WIN32_FIND_DATAW files[CAPACITY];
    static THREAD_LOCAL WCHAR pattern[PATH_LENGTH + 1];
    static THREAD_LOCAL size_t prefix, count;
    const WCHAR *slash = leaf ? wcsrchr(path, '/') : NULL;
    HANDLE search;

    if (slash != NULL)
    {
        size_t length = slash + 1 - path;
        size_t i;

        if ((prefix != length) || (wcsncmp(pattern, path, length) != 0))
        {
            prefix = length;
            wmemcpy(pattern, path, prefix);
            wcscpy(pattern + prefix, L"*");
            search = FindFirstFileExW(pattern, FindExInfoBasic, files, FindExSearchNameMatch, NULL, 0);
            count = CAPACITY;
            if (search != INVALID_HANDLE_VALUE)
            {
                count = 1;
                while ((count < CAPACITY) && FindNextFileW(search, &files[count]))
                    count++;
                if ((count < CAPACITY) && (GetLastError() != ERROR_NO_MORE_FILES))
                    count = CAPACITY;
                FindClose(search);
            }
        }
        if (count < CAPACITY)
        {
            for (i = 0; i < count; i++)
                if (wcscmp(files[i].cFileName, slash + 1) == 0)
                {
                    *entry = files[i];
                    return true;
                }
            /* Retain diagnostics for incorrect capitalization. */
            for (i = 0; i < count; i++)
                if (CompareStringOrdinal(files[i].cFileName, -1, slash + 1, -1, TRUE) == CSTR_EQUAL)
                    break;
            if (i == count)
                return false;
        }
    }
    search = FindFirstFileW(path, entry);
    if (search == INVALID_HANDLE_VALUE)
        return false;
    FindClose(search);
    return true;
}
#else
/* On case-insensitive mounts stat alone accepts the wrong spelling. Keep just the last
   directory listing so loading a set of tiles doesn't rescan it for every image. */
static THREAD_LOCAL char sListedFolder[PATH_LENGTH];
static THREAD_LOCAL Listing sListing;

static bool listed_asset(const char *folder, const char *name)
{
    size_t i;

    if (strcmp(folder, sListedFolder) != 0)
    {
        free_listing(&sListing);
        if (file_find_in_folder(folder, collect_name, &sListing))
        {
            sListedFolder[0] = '\0';
            return false;
        }
        strcpy(sListedFolder, folder);
    }
    for (i = 0; i < sListing.count; i++)
        if (strcmp(name, sListing.names[i]) == 0)
            return true;
    return false;
}

static bool matching_name(const char *name, void *wanted)
{
    return strcmp(name, wanted) == 0;
}
#endif

void file_release_listing(void)
{
#ifndef _WIN32
    free_listing(&sListing);
    sListedFolder[0] = '\0';
#endif
}

/* Work backwards so ordinary misses cost one lookup, even for an absent view deep in a model. */
bool file_is_asset(const char *path)
{
    static THREAD_LOCAL char previous[PATH_LENGTH];
    char copy[PATH_LENGTH], *slash;
    bool leaf = true;

    if (!file_is_local_path(path) || (strlen(path) >= sizeof(copy)))
        return false;
    strcpy(copy, path);
    do
    {
        slash = strrchr(copy, '/');
#ifdef _WIN32
        WCHAR wide[PATH_LENGTH];
        WIN32_FIND_DATAW entry;

        if (!to_wide(copy, wide, PATH_LENGTH) || !asset_entry(wide, leaf, &entry))
            return false;
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (leaf && (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ||
            (wcscmp(entry.cFileName, slash ? wcsrchr(wide, '/') + 1 : wide) != 0))
            break;
        if (slash != NULL)
            *slash = '\0';
#else
        struct stat info;

        if (lstat(copy, &info) != 0)
            return false;
        if (leaf ? !S_ISREG(info.st_mode) : !S_ISDIR(info.st_mode))
            break;
        if (slash != NULL)
            *slash = '\0';
        const char *folder = slash ? copy : ".";
        char *name = slash ? slash + 1 : copy;
        if (leaf ? !listed_asset(folder, name) : !file_find_in_folder(folder, matching_name, name))
            break;
#endif
        /* Pack contents are fixed at launch. Reuse the checked parent of neighbouring assets,
           including the common prefix when moving from one model folder to the next. */
        if ((slash == NULL) || ((strncmp(previous, path, slash - copy) == 0) && (previous[slash - copy] == '/')))
        {
            strcpy(previous, path);
            return true;
        }
        leaf = false;
    } while (true);
    fprintf(stderr, "%s: expected a regular file with exact spelling and no links\n", path);
    return false;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

bool file_find_sorted(const char *folder, bool (*accepts)(const char *name, void *context), void *context)
{
    Listing list = { 0 };
    bool found = false;
    size_t i;

    if (file_find_in_folder(folder, collect_name, &list))
        fprintf(stderr, "%s: out of memory listing folder\n", folder);
    else if (list.count > 0)
    {
        qsort(list.names, list.count, sizeof(char *), by_name);
        for (i = 0; !found && (i < list.count); i++)
            if (list.names[i][0] != '.')
                found = accepts(list.names[i], context);
    }
    free_listing(&list);
    return found;
}

bool file_make_folder(const char *path)
{
#ifdef _WIN32
    WCHAR wide[PATH_LENGTH];

    return to_wide(path, wide, PATH_LENGTH) && ((_wmkdir(wide) == 0) || (errno == EEXIST));
#else
    return (mkdir(path, 0755) == 0) || (errno == EEXIST);
#endif
}

bool file_close_synced(FILE *file)
{
    bool ok = (fflush(file) == 0) && !ferror(file);

#ifdef _WIN32
    ok = ok && (_commit(_fileno(file)) == 0);
#else
    ok = ok && (fsync(fileno(file)) == 0);
#endif
    return (fclose(file) == 0) && ok;
}

bool file_replace(const char *from, const char *to)
{
#ifdef _WIN32
    WCHAR wideFrom[PATH_LENGTH], wideTo[PATH_LENGTH];

    return to_wide(from, wideFrom, PATH_LENGTH) && to_wide(to, wideTo, PATH_LENGTH) &&
           (MoveFileExW(wideFrom, wideTo, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0);
#else
    return rename(from, to) == 0;
#endif
}

FILE *file_open_preferences(const char *path, char *temp, size_t size)
{
    unsigned int copy = 0;
    int length = snprintf(temp, size, "%s.tmp", path);

    while ((length >= 0) && ((size_t)length < size))
    {
        FILE *file = file_open(temp, "wx");

        if ((file != NULL) || (errno != EEXIST))
            return file;
        length = snprintf(temp, size, "%s.tmp.%u", path, ++copy);
    }
    return NULL;
}

bool file_commit_preferences(FILE *file, const char *temp, const char *path)
{
    if (file_close_synced(file) && file_replace(temp, path))
        return true;
    remove(temp);
    return false;
}
