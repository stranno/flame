/* FLAME Windows CLI, 2026-12-19. LGPL-2.0-or-later.
 * Explorer passes one argument per dropped file. Keep each encoder invocation
 * isolated because the frontend has process-global parser and progress state. */
static int
is_batch(int argc, wchar_t **argv)
{
    int i;
    if (argc < 3) return 0;
    for (i = 1; i < argc; ++i) {
        if (argv[i][0] == L'-') return 0;
        if (argc == 3 && GetFileAttributesW(argv[i]) == INVALID_FILE_ATTRIBUTES)
            return 0;
    }
    return 1;
}

static int
batch_encode(const wchar_t *exe, const wchar_t *source)
{
    wchar_t path[MAX_PATH], dir[MAX_PATH], dest[MAX_PATH], temp[MAX_PATH];
    wchar_t cmd[3 * MAX_PATH + 64], *leaf, *ext;
    STARTUPINFOW startup = {0};
    PROCESS_INFORMATION process;
    DWORD length, code = 1;
    int result = 1;
    length = GetFullPathNameW(source, MAX_PATH, path, &leaf);
    if (!length || length >= MAX_PATH || !leaf ||
        (GetFileAttributesW(path) & FILE_ATTRIBUTE_DIRECTORY)) return 1;
    ext = wcsrchr(leaf, L'.');
    if (!ext || ext == leaf || (ext - path) + 5 > MAX_PATH) return 1;
    if (!_wcsicmp(ext, L".mp3")) return 2; /* never re-encode over a source */
    wcscpy(dest, path);
    wcscpy(dest + (ext - path), L".mp3");
    if (GetFileAttributesW(dest) != INVALID_FILE_ATTRIBUTES) return 2;
    wcscpy(dir, path);
    dir[leaf - path] = 0;
    if (!GetTempFileNameW(dir, L"flm", 0, temp)) return 1;

    /* Paths are absolute file names, so cannot contain quotes or end with
     * a separator. No shell is involved, including for names with & or %. */
    startup.cb = sizeof(startup);
    swprintf(cmd, sizeof(cmd)/sizeof(*cmd), L"\"%ls\" --batch-item \"%ls\" \"%ls\"",
             exe, path, temp);
    if (CreateProcessW(exe, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &process)) {
        CloseHandle(process.hThread);
        if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(process.hProcess, &code) && code == 0) {
            /* Publish only complete output. MoveFileW never replaces a file. */
            if (MoveFileW(temp, dest)) result = 0;
            else if (GetLastError() == ERROR_ALREADY_EXISTS) result = 2;
        }
        CloseHandle(process.hProcess);
    }
    if (result) DeleteFileW(temp);
    return result;
}

#include <io.h>
static void
batch_progress(int index, int total, wchar_t *path)
{
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(stderr));
    DWORD mode, written;
    fprintf(stderr, "[%d/%d] ", index, total);
    fflush(stderr);
    if (!GetConsoleMode(h, &mode) ||
        !WriteConsoleW(h, path, (DWORD)wcslen(path), &written, NULL)) {
        char *name = unicodeToUtf8(path);
        fputs(name ? name : "?", stderr);
        free(name);
    }
    fputc('\n', stderr);
}

static int
run_batch(int argc, wchar_t **argv)
{
    wchar_t exe[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, exe, MAX_PATH);
    int i, failed = 0, skipped = 0;
    if (!len || len >= MAX_PATH) return 1;
    for (i = 1; i < argc; ++i) {
        int rc;
        batch_progress(i, argc-1, argv[i]);
        rc = batch_encode(exe, argv[i]);
        if (rc == 2) {
            ++skipped;
            fprintf(stderr, "Skipped: MP3 input or output already exists.\n");
        } else if (rc) {
            ++failed;
            fprintf(stderr, "Conversion failed.\n");
        }
    }
    fprintf(stderr, "Batch: %d encoded, %d skipped, %d failed.\n",
            argc-1-skipped-failed, skipped, failed);
    return failed != 0;
}
