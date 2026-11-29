#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define XDVDFS_SECTOR_SIZE 2048u
#define XDVDFS_MAX_SECTORS_PER_READ 512u
#define IOCTL_XDVDFS_READ_SECTORS CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_READ_DATA)

typedef struct {
    uint64_t StartingSector;
    uint32_t SectorCount;
} XDVDFS_READ_REQUEST;

static int parse_u64(const char *text, uint64_t *value) {
    char *end = NULL;
    unsigned long long parsed;
    if (!text || !*text || *text == '-') return 0;
    parsed = strtoull(text, &end, 0);
    if (!end || *end != '\\0') return 0;
    *value = (uint64_t)parsed;
    return 1;
}

int main(int argc, char **argv) {
    uint64_t sector = 0, count64 = 0;
    DWORD bytes = 0;
    HANDLE device, output;
    XDVDFS_READ_REQUEST request;
    unsigned char *buffer;
    DWORD totalBytes;

    if (argc != 4 || !parse_u64(argv[1], &sector) || !parse_u64(argv[2], &count64) ||
        count64 == 0 || count64 > XDVDFS_MAX_SECTORS_PER_READ ||
        sector > UINT64_MAX / XDVDFS_SECTOR_SIZE) {
        fprintf(stderr, "Usage: xdvdfs-sector-read <starting-sector> <sector-count 1..512> <output.bin>\\n");
        return 2;
    }
    totalBytes = (DWORD)(count64 * XDVDFS_SECTOR_SIZE);
    request.StartingSector = sector;
    request.SectorCount = (uint32_t)count64;
    buffer = (unsigned char *)malloc(totalBytes);
    if (!buffer) { fprintf(stderr, "Out of memory\\n"); return 3; }

    device = CreateFileW(L"\\\\.\\XboxXdvdfsReader", GENERIC_READ, 0, NULL,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (device == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Cannot open driver device (error %lu). Is the signed driver installed and running?\\n", GetLastError());
        free(buffer); return 4;
    }
    if (!DeviceIoControl(device, IOCTL_XDVDFS_READ_SECTORS, &request, sizeof(request),
        buffer, totalBytes, &bytes, NULL)) {
        fprintf(stderr, "Sector read failed (error %lu).\\n", GetLastError());
        CloseHandle(device); free(buffer); return 5;
    }
    CloseHandle(device);
    if (bytes != totalBytes) {
        fprintf(stderr, "Short read: received %lu of %lu bytes.\\n", bytes, totalBytes);
        free(buffer); return 6;
    }

    output = CreateFileA(argv[3], GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (output == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Cannot create output file (error %lu).\\n", GetLastError());
        free(buffer); return 7;
    }
    if (!WriteFile(output, buffer, totalBytes, &bytes, NULL) || bytes != totalBytes) {
        fprintf(stderr, "Output write failed or short (error %lu).\\n", GetLastError());
        CloseHandle(output); free(buffer); return 8;
    }
    CloseHandle(output);
    free(buffer);
    printf("Saved %lu bytes from sector %llu to %s\\n", totalBytes,
        (unsigned long long)sector, argv[3]);
    return 0;
}
