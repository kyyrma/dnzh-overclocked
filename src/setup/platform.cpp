#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <shobjidl.h>
#include <SDL.h>
#include <SDL_syswm.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include "install.h"

namespace setup {
// Hold an advisory lock for the process lifetime without creating a
// permanent lock file. Ordinary games can share it. Setup needs exclusivity.
bool lock_folder(bool exclusive)
{
#ifdef _WIN32
    static HANDLE file = INVALID_HANDLE_VALUE;
    if (file == INVALID_HANDLE_VALUE)
    {
        wchar_t exe[32768];
        if (!GetModuleFileNameW(nullptr, exe, 32768))
            return true;
        file = CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (file == INVALID_HANDLE_VALUE)
        return true;
    OVERLAPPED region{};
    region.OffsetHigh = 1; // Beyond EOF, so reads of the binary are unaffected.
    DWORD mode = LOCKFILE_FAIL_IMMEDIATELY | (exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0);
    return LockFileEx(file, mode, 0, 1, 0, &region) || GetLastError() != ERROR_LOCK_VIOLATION;
#else
    static int folder = open(".", O_RDONLY | O_CLOEXEC);
    return folder < 0 || flock(folder, (exclusive ? LOCK_EX : LOCK_SH) | LOCK_NB) == 0 || errno != EWOULDBLOCK;
#endif
}

Path browse(SDL_Window *window, Picker kind)
{
    Path result;
#ifdef _WIN32
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info))
        return result;
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog *dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
    {
        DWORD flags = FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST;
        if (kind == Picker::Folder)
            flags |= FOS_PICKFOLDERS;
        dialog->SetOptions(flags);
        dialog->SetTitle(kind == Picker::Rom ? L"Open ROM" : L"Open Packs");
        if (kind != Picker::Folder)
        {
            COMDLG_FILTERSPEC types[] = { { L"ROMs", L"*.z64;*.n64;*.v64;*.rom" },
                                          { L"ZIP files", L"*.zip" } };
            dialog->SetFileTypes(1, &types[kind == Picker::Rom ? 0 : 1]);
        }
        IShellItem *item = nullptr;
        if (SUCCEEDED(dialog->Show(info.info.win.window)) && SUCCEEDED(dialog->GetResult(&item)))
        {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (SUCCEEDED(com))
        CoUninitialize();
#else
#ifdef __APPLE__
    const char *command =
        kind == Picker::Folder ? "osascript -e 'POSIX path of (choose folder with prompt \"Open Packs\")'"
        : kind == Picker::Rom  ? "osascript -e 'POSIX path of (choose file with prompt \"Open ROM\")'"
                               : "osascript -e 'POSIX path of (choose file with prompt \"Open Packs\")'";
#else
    const char *command =
        kind == Picker::Folder ? "if command -v kdialog >/dev/null; then kdialog --getexistingdirectory .; else zenity "
                                 "--file-selection --directory --title='Open Packs'; fi"
        : kind == Picker::Rom
            ? "if command -v kdialog >/dev/null; then kdialog --getopenfilename . '*.z64 *.n64 *.v64 *.rom'; else "
              "zenity --file-selection --title='Open ROM' --file-filter='*.z64 *.n64 *.v64 *.rom' --file-filter='*'; fi"
            : "if command -v kdialog >/dev/null; then kdialog --getopenfilename . '*.zip'; else zenity "
              "--file-selection --title='Open Packs' --file-filter='*.zip' --file-filter='*'; fi";
#endif
    if (FILE *pipe = popen(command, "r"))
    {
        char path[ROM_PATH_LENGTH];
        if (fgets(path, sizeof(path), pipe))
        {
            path[strcspn(path, "\r\n")] = 0;
            result = path;
        }
        int status = pclose(pipe);
        if (status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 127)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Setup",
                                     "Drag the file here or install Zenity or KDialog to browse for files.", window);
    }
#endif
    return result;
}

bool linked(const Path &path)
{
#ifdef _WIN32
    DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return fs::is_symlink(path);
#endif
}
} // namespace setup
